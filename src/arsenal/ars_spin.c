/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_spin.c -- key 4: the Thrasher (first called the Spin-up), a bullet gun that winds up (2026-12-14).
//
//   fire:   held, it fires faster and straighter the longer it is held, and the shooter walks slower
//           the faster it spins.  Let go and the spin runs down.
//   +use:   Recoil ride.  Held, the stored spin leaves as a furious stream whose recoil shoves the
//           shooter backward along the aim until the spin is gone: the emergency way out.
//
// The spin is on the gauge.  The Machinegun stands in for it in the inventory; it never fires for a
// person (ARS_SpinThink takes the fire button).  Bots keep the stock gun.  It runs on bullets.  Every
// number is a draft for play.

#include "../g_local.h"
#include "arsenal.h"

#define SPIN_UP             2.5f    // seconds of held fire from nothing to full spin
#define SPIN_DOWN           1.5f    // seconds for a full spin to run down
#define SPIN_RATE_MIN       4.0f    // shots a second with no spin
#define SPIN_RATE_MAX       20.0f   // and at full spin
#define SPIN_DAMAGE         8       // a bullet: 32 a second cold, 160 a second at full spin (6 at first: a bit weak)
#define SPIN_SPREAD_MIN     120     // spread at full spin
#define SPIN_SPREAD_MAX     700     // and with none
#define SPIN_WALK           0.35f   // share of the shooter's speed left at full spin (0.5 was not enough of a price)
#define RIDE_MIN            0.2f    // spin it takes to start a ride
#define RIDE_TIME           1.5f    // seconds a full spin lasts in a ride (1.0 at first)
#define RIDE_SHOTS          3       // bullets a server frame in a ride: 30 a second
#define RIDE_DAMAGE         6       // a ride bullet: 180 a second
#define RIDE_SPREAD         450
#define RIDE_PUSH           110.0f  // speed backward a server frame of the ride adds (gravity takes 80)
#define RIDE_KICK           350.0f  // and the first frame of a ride adds this at once, so a short ride on little spin still throws
#define RIDE_TOP            750.0f  // and the most the ride gives along the aim
#define RIDE_WAIT           5       // server frames after a ride before the gun fires again
#define DUMP_MIN            0.2f    // (the first alt-fire, a blast of shot; unused)
#define DUMP_SHOT_MIN       8       // pellets of the blast at that spin
#define DUMP_SHOT_MAX       24      // and at full spin (a bullet each)
#define DUMP_DAMAGE         5       // a pellet: 120 with all of a full blast
#define DUMP_SPREAD         900
#define DUMP_KICK_MIN       300.0f  // the shooter's speed backward from the blast
#define DUMP_KICK_MAX       800.0f
#define DUMP_WAIT           8       // server frames after a blast before the gun fires again
// Sounds of our own, in the client pack (silent without it).
#define SPIN_SOUND_FIRE     "arsenal/spinup_fire.wav"   // one shot; played for every bullet
#define SPIN_SOUND_LOOP     "arsenal/spinup_loop.wav"   // the barrels turning, while there is spin
#define SPIN_SOUND_DOWN     "arsenal/spinup_down.wav"   // fire let go with the barrels turning fast
#define SPIN_SOUND_BLAST    "arsenal/spinup_blast.wav"
#define SPIN_DOWN_MIN       0.4f    // spin it takes for the wind-down to be heard

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_SpinThink
    bool    use_was;
    float   spin;       // 0..1
    float   owed;       // shots owed, carried between server frames
    int     next;       // framenum it may fire again (after a blast)
    int     dry_next;
    bool    firing;     // fire was held at the last frame
    bool    riding;     // the recoil ride is on
} ars_spin_t;

static ars_spin_t ars_sp[MAX_CLIENTS];

static ars_spin_t *ARS_Sp(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_sp[c] : NULL;
}

static bool ARS_SpinOwns(edict_t *ent)
{
    return ARS_GunOn("thrasher") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_SpinInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_SpinOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Machinegun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// ars_slide.c: no crouch slide while this gun is firing -- shooting it plants its holder.  With
// fire let go the slide is back (it was refused with the gun in hand at first; too much).
bool ARS_SpinHolding(edict_t *ent)
{
    ars_spin_t *r = ARS_Sp(ent);

    return r && (r->firing || r->riding) && ARS_SpinInHand(ent);
}

// p_weapon.c Weapon_Machinegun, before it looks at the fire button.
void ARS_SpinThink(edict_t *ent)
{
    ars_spin_t *r = ARS_Sp(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_SpinOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

// ars_status.c ARS_StatusMove: the faster it spins, the slower its holder walks (1 = not slowed).
float ARS_SpinSlow(edict_t *ent)
{
    ars_spin_t *r = ARS_Sp(ent);

    // Not in a slide: the client predicts a slide's movement from the move keys, and keys the server
    // scales down behind its back made every slide with spin left in the gun jerk (and fed the
    // crouched run at its end).  Firing ends a slide anyway.
    if (!r || r->spin <= 0 || !ARS_SpinInHand(ent) || ARS_Sliding(ent))
        return 1;
    return 1 - (1 - SPIN_WALK) * r->spin;
}

// Take up to `n` bullets; returns how many there were.
static int ARS_SpinPay(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Bullets");
    int idx, have;

    if (((int)dmflags->value & DF_INFINITE_AMMO) || !it)
        return n;
    idx = ITEM_INDEX(it);
    have = ent->client->pers.inventory[idx];
    if (have < n)
        n = have;
    ent->client->pers.inventory[idx] -= n;
    return n;
}

// Once a server frame for each person.
void ARS_SpinFrame(edict_t *ent)
{
    ars_spin_t *r = ARS_Sp(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye;
    bool attack, use, press, ride, dry = false;
    int shots, got, spread, i;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    press = use && !r->use_was;
    r->use_was = use;
    if (level.intermission_framenum || !ARS_SpinInHand(ent)) {
        r->spin = 0;    // put away, it stops
        r->owed = 0;
        r->firing = false;
        r->riding = false;
        if (cl->weapon_sound == gi.soundindex(SPIN_SOUND_LOOP))
            cl->weapon_sound = 0;
        return;
    }
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    // Recoil ride: +use held with spin stored.  The spin leaves as a furious stream and its recoil
    // shoves the holder backward along the aim for as long as it lasts.  (The first alt-fire was one
    // blast of shot: a shotgun, on the bullet key.)
    ride = use && level.framenum >= r->next && (r->riding ? r->spin > 0 : (press && r->spin >= RIDE_MIN));
    if (!ride) {
        if (r->riding) {
            r->riding = false;
            r->next = level.framenum + RIDE_WAIT;
        } else if (press && level.framenum >= r->next)
            dry = true;     // nothing stored
    }
    if (ride) {
        got = ARS_SpinPay(ent, RIDE_SHOTS);
        if (got > 0) {
            float back, push = RIDE_PUSH + (r->riding ? 0 : RIDE_KICK);

            for (i = 0; i < got; i++) {
                fire_bullet(ent, eye, forward, RIDE_DAMAGE, 2, RIDE_SPREAD, RIDE_SPREAD, MOD_MACHINEGUN);
                gi.sound(ent, CHAN_AUTO, gi.soundindex(SPIN_SOUND_FIRE), 1, ATTN_NORM, i * FRAMETIME / got);
            }
            if (!r->riding && ent->groundentity && ent->velocity[2] < 140)
                ent->velocity[2] = 140;     // off the floor as it begins, or friction eats the ride
            ent->groundentity = NULL;
            // the shove, up to a top speed backward along the aim
            back = -DotProduct(ent->velocity, forward);
            if (back < RIDE_TOP)
                VectorMA(ent->velocity, -(push < RIDE_TOP - back ? push : RIDE_TOP - back), forward, ent->velocity);
            cl->kick_angles[0] = -3 - crandom();
            PlayerNoise(ent, eye, PNOISE_WEAPON);
            r->riding = true;
            r->owed = 0;
            r->spin -= FRAMETIME / RIDE_TIME;
            if (r->spin <= 0) {
                r->spin = 0;
                r->riding = false;
                r->next = level.framenum + RIDE_WAIT;
            }
        } else {
            dry = true;
            r->riding = false;
        }
    } else if (attack && level.framenum >= r->next) {
        r->owed += (SPIN_RATE_MIN + (SPIN_RATE_MAX - SPIN_RATE_MIN) * r->spin) * FRAMETIME;
        shots = (int)r->owed;
        r->owed -= shots;
        if (shots > 0) {
            got = ARS_SpinPay(ent, shots);
            spread = SPIN_SPREAD_MAX - (int)((SPIN_SPREAD_MAX - SPIN_SPREAD_MIN) * r->spin);
            for (i = 0; i < got; i++)
                fire_bullet(ent, eye, forward, SPIN_DAMAGE, 2, spread, spread, MOD_MACHINEGUN);
            if (got > 0) {
                // its own report for every bullet, the second and third of a server frame started a
                // little later so they are heard apart.  No muzzle flash: it brings the stock gun's sound.
                for (i = 0; i < got && i < 3; i++)
                    gi.sound(ent, CHAN_AUTO, gi.soundindex(SPIN_SOUND_FIRE), 1, ATTN_NORM, i * FRAMETIME / got);
                cl->kick_angles[0] = -1 - crandom() * 0.5f;
                PlayerNoise(ent, eye, PNOISE_WEAPON);
            } else
                dry = true;
        }
        r->spin += FRAMETIME / SPIN_UP;
        if (r->spin > 1)
            r->spin = 1;
    } else if (r->spin > 0) {
        r->spin -= FRAMETIME / SPIN_DOWN;
        if (r->spin < 0)
            r->spin = 0;
        r->owed = 0;
    }
    if (r->firing && !attack && r->spin >= SPIN_DOWN_MIN)
        gi.sound(ent, CHAN_WEAPON, gi.soundindex(SPIN_SOUND_DOWN), 1, ATTN_NORM, 0);
    r->firing = attack;
    // the barrels' whine while fire is held and they turn; the wind-down takes over when it is let go
    cl->weapon_sound = ((attack && r->spin > 0.05f) || r->riding) ? gi.soundindex(SPIN_SOUND_LOOP) : 0;
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// g_spawn.c: a map starts.
void ARS_SpinPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("thrasher")) {
        gi.soundindex(SPIN_SOUND_FIRE);
        gi.soundindex(SPIN_SOUND_LOOP);
        gi.soundindex(SPIN_SOUND_DOWN);
    }
}

// The gauge: spin.
int ARS_SpinGauge(edict_t *ent, const char **label)
{
    ars_spin_t *r = ARS_Sp(ent);

    if (!r || !ARS_SpinInHand(ent))
        return -1;
    *label = "SPIN";
    return (int)(r->spin * 10 + 0.5f);
}

void ARS_SpinClear(edict_t *ent)
{
    ars_spin_t *r = ARS_Sp(ent);

    if (r)
        memset(r, 0, sizeof(*r));
}
