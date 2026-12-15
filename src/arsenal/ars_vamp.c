/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_vamp.c -- key 4: the vampire gun (first version, 2026-12-15; its name is open).
//
//   fire:   a stream of bullets.  Every hit on a player gives part of the health it took to the
//           shooter, and fills a blood meter.  A full meter pays out a short quad damage.
//   +use:   Blood price.  The quad now, the missing part of the meter paid from the shooter's own
//           health.  It is taken as real damage -- the red flash and the cry of pain -- and the quad
//           starts a moment after, so the cost is seen before the reward.  It can never kill.
//
// The meter is on the gauge.  It is an item of its own, `weapon_ars_vampire`, wearing the
// Machinegun's models.  The quad is the real one (the shell, the timer), and this gun multiplies
// its own damage by it; the other arsenal guns do not look at quad yet.  It runs on bullets.  Bots
// are not given it.  Every number is a draft for play.

#include "../g_local.h"
#include "arsenal.h"

#define VAMP_RATE           10      // bullets a second: one a server frame
#define VAMP_DAMAGE         7       // 70 a second: weaker than its neighbours, it pays in health
#define VAMP_SPREAD         0.02f
#define VAMP_STEAL          0.4f    // share of the health a hit took that the shooter gets
#define VAMP_METER          120.0f  // health taken that fills the meter
#define VAMP_QUAD           40      // server frames of quad a full meter pays
#define VAMP_PRICE          60.0f   // health an empty meter costs to buy; a part-full one in proportion
#define VAMP_PRICE_MIN      5       // health that must be left after paying
#define VAMP_DELAY          3       // server frames between the payment and the quad

typedef struct {
    bool    attack;     // the fire button, taken by ARS_VampThink
    bool    use_was;
    float   meter;      // 0..1
    int     quad_at;    // framenum a bought quad starts (0 = none owed)
    int     dry_next;
} ars_vamp_t;

static ars_vamp_t ars_vp[MAX_CLIENTS];

static ars_vamp_t *ARS_Vp(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_vp[c] : NULL;
}

static bool ARS_VampOwns(edict_t *ent)
{
    return ARS_GunOn("vampire") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_VampInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_VampOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Vampire Gun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_ArsVampire, before it looks at the fire button.
void ARS_VampThink(edict_t *ent)
{
    ars_vamp_t *r = ARS_Vp(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_VampOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_VampPay(edict_t *ent)
{
    const gitem_t *it = FindItem("Bullets");
    int idx;

    if (((int)dmflags->value & DF_INFINITE_AMMO) || !it)
        return true;
    idx = ITEM_INDEX(it);
    if (ent->client->pers.inventory[idx] < 1)
        return false;
    ent->client->pers.inventory[idx]--;
    return true;
}

static bool ARS_VampQuad(edict_t *ent)
{
    return ent->client->quad_framenum > level.framenum;
}

static void ARS_VampGiveQuad(edict_t *ent, ars_vamp_t *r)
{
    gclient_t *cl = ent->client;

    cl->quad_framenum = (cl->quad_framenum > level.framenum ? cl->quad_framenum : level.framenum) + VAMP_QUAD;
    gi.sound(ent, CHAN_ITEM, gi.soundindex("items/damage.wav"), 1, ATTN_NORM, 0);
    r->meter = 0;
}

// One bullet.  Returns the health it took from a player.
static int ARS_VampShot(edict_t *ent, vec3_t eye, vec3_t forward, vec3_t right, vec3_t up)
{
    vec3_t dir, end;
    trace_t tr;
    edict_t *v;
    int before, took;

    VectorMA(forward, crandom() * VAMP_SPREAD, right, dir);
    VectorMA(dir, crandom() * VAMP_SPREAD, up, dir);
    VectorNormalize(dir);
    VectorMA(eye, 8192, dir, end);
    tr = gi.trace(eye, NULL, NULL, end, ent, MASK_SHOT);
    if (tr.fraction >= 1 || (tr.surface && (tr.surface->flags & SURF_SKY)))
        return 0;
    v = tr.ent;
    if (!v || !v->takedamage) {
        gi.WriteByte(svc_temp_entity);
        gi.WriteByte(TE_GUNSHOT);
        gi.WritePosition(tr.endpos);
        gi.WriteDir(tr.plane.normal);
        gi.multicast(tr.endpos, MULTICAST_PVS);
        return 0;
    }
    before = v->health;
    T_Damage(v, ent, ent, dir, tr.endpos, tr.plane.normal, VAMP_DAMAGE * (ARS_VampQuad(ent) ? 4 : 1), 4,
             DAMAGE_BULLET, MOD_MACHINEGUN);
    if (!v->client || v == ent)
        return 0;
    took = before - (v->health > 0 ? v->health : 0);
    return took > 0 ? took : 0;
}

// Once a server frame for each person.
void ARS_VampFrame(edict_t *ent)
{
    ars_vamp_t *r = ARS_Vp(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye;
    bool attack, use, press, dry = false;
    int took, cost;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    press = use && !r->use_was;
    r->use_was = use;
    if (ent->health <= 0 || ent->deadflag) {
        r->quad_at = 0;
        return;
    }
    if (r->quad_at && level.framenum >= r->quad_at) {  // the quad that was paid for
        r->quad_at = 0;
        ARS_VampGiveQuad(ent, r);
    }
    if (level.intermission_framenum || !ARS_VampInHand(ent))
        return;
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    if (press) {
        cost = (int)((1 - r->meter) * VAMP_PRICE + 0.5f);
        if (ARS_VampQuad(ent) || r->quad_at || cost < 1 || ent->health - cost < VAMP_PRICE_MIN)
            dry = true;     // already quad, or it would cost too much of what is left
        else {
            // real damage, past armor: the red flash and the cry are the receipt
            T_Damage(ent, ent, ent, vec3_origin, ent->s.origin, vec3_origin, cost, 0,
                     DAMAGE_NO_ARMOR | DAMAGE_NO_PROTECTION, MOD_UNKNOWN);
            r->meter = 1;
            r->quad_at = level.framenum + VAMP_DELAY;
        }
    }
    if (attack) {
        if (!ARS_VampPay(ent))
            dry = true;
        else {
            took = ARS_VampShot(ent, eye, forward, right, up);
            gi.WriteByte(svc_muzzleflash);
            gi.WriteShort(ent - g_edicts);
            gi.WriteByte(MZ_MACHINEGUN | (cl->silencer_shots ? MZ_SILENCED : 0));
            gi.multicast(ent->s.origin, MULTICAST_PVS);
            PlayerNoise(ent, eye, PNOISE_WEAPON);
            if (took > 0) {
                int heal = (int)(took * VAMP_STEAL + 0.5f);

                if (heal < 1)
                    heal = 1;
                if (ent->health < ent->max_health) {
                    ent->health += heal;
                    if (ent->health > ent->max_health)
                        ent->health = ent->max_health;
                }
                if (!ARS_VampQuad(ent) && !r->quad_at) {
                    r->meter += took / VAMP_METER;
                    if (r->meter >= 1)
                        ARS_VampGiveQuad(ent, r);   // full: it pays out
                }
            }
        }
    }
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: the blood meter; full for as long as the quad it paid lasts.
int ARS_VampGauge(edict_t *ent, const char **label)
{
    ars_vamp_t *r = ARS_Vp(ent);

    if (!r || !ARS_VampInHand(ent))
        return -1;
    if (ARS_VampQuad(ent) || r->quad_at) {
        *label = "QUAD";
        return 10;
    }
    *label = "BLOOD";
    return (int)(r->meter * 10 + 0.5f);
}

// A new life starts with an empty meter.
void ARS_VampClear(edict_t *ent)
{
    ars_vamp_t *r = ARS_Vp(ent);

    if (r)
        memset(r, 0, sizeof(*r));
}

void ARS_VampPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("vampire"))
        gi.soundindex("items/damage.wav");
}
