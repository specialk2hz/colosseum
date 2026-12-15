/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_overburn.c -- key 2: Overburn, a shotgun that runs hot (first version, 2026-12-14).
// It took the place of the Blunderbuss, which played as an ordinary shotgun and was dropped.
//
//   fire:   a burst.  One press fires two shots from a cold gun, three from a warm one, four from a
//           hot one, and a burst once started cannot be stopped (it was one shot a press at first,
//           which was dull).  A shot is five pellets in a FIXED pattern, a ring of four and one in
//           the middle, so every pellet is placed by the aim.  Each pellet that hits leaves a slight
//           burn, worth more the closer the target stands.  Every shot heats the gun.
//   heat:   on the gauge.  Warm, the shooter runs a little faster and the pellets hit harder; hot,
//           more of both and the burn doubles.  At full heat the shooter catches fire, and the gun
//           still fires.  Heat drains when the gun rests, also while another gun is in hand, and
//           water empties it at once.
//   +use:   Vent.  All the heat leaves as a ring of flame around the shooter, the bigger the hotter
//           the gun was.  It is the way out of catching fire, and a finisher close in.
//
// A player who dies with this gun's burn on them while their killer's gun is hot bursts into flame
// on whoever stands near.  Its fire is the mod's fire: it lights fuel.  The Chaingun stands in for it
// in the inventory; it never fires for a person (ARS_OverThink takes the fire button).  Bots keep
// the stock gun.  It runs on shells.  Every number is a draft for play.

#include "../g_local.h"
#include "arsenal.h"

#define OVER_PELLETS        5       // a shot: a ring of four and one in the middle
#define OVER_RING           0.06f   // the ring's radius, as a slope off the aim (about 3.4 degrees)
#define OVER_BURST_COLD     2       // shots in a burst: it grows with the heat the gun has when fire is pressed
#define OVER_BURST_WARM     3
#define OVER_BURST_HOT      4
#define OVER_BURST_GAP      1       // server frames between the shots of a burst
#define OVER_DAMAGE_COLD    6
#define OVER_DAMAGE_WARM    7
#define OVER_DAMAGE_HOT     9
#define OVER_WARM           0.3f
#define OVER_HOT            0.7f
#define OVER_REFIRE         9       // server frames from a burst's last shot to the next burst
#define OVER_SHELLS         1
#define OVER_HEAT_SHOT      (1.0f / 11) // the eleventh shot from cold is the one that overheats (it was the tenth)
#define OVER_COOL           0.10f   // heat lost a second at rest
#define OVER_COOL_WAIT      10      // server frames after a shot before it starts to drain
#define OVER_COOL_WAIT_FULL 20      // and after a shot at full heat
#define OVER_RUN_WARM       330.0f  // run speed warm and hot (300 is the game's)
#define OVER_RUN_HOT        360.0f
#define BURN_FRAMES         20      // a pellet's burn lasts this long after the last hit
#define BURN_TICK           5       // server frames between its ticks
#define BURN_MAX            16      // damage a tick at most, however many pellets
#define BURN_NEAR           150.0f  // inside this the burn is doubled
#define BURN_FAR            400.0f  // fading to the plain burn out here
#define BURST_R             120.0f  // a victim dying under a hot gun's burn sets fire to players this near
#define VENT_MIN            0.15f   // heat it takes to vent at all
#define VENT_DAMAGE         40      // at the shooter, from full heat
#define VENT_R              250.0f  // its reach from full heat (150 at first: he wanted more)
#define VENT_WAIT           10      // server frames between vents
#define VENT_PUFFS          8
#define VENT_SHOWN          4       // server frames the ring is drawn
#define OVER_SOUND_FIRE     "arsenal/overburn_fire.wav" // our own, in the client pack (silent without it)
#define OVER_SOUND_VENT     "weapons/rocklf1a.wav"
#define OVER_SPRITE         "sprites/arspuff.sp2"   // our own ball of fire (the client pack)

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_OverThink
    bool    use_was;
    int     next;       // framenum the next burst may begin
    int     burst;      // shots of the running burst still to leave
    int     burst_next; // framenum the next of them leaves
    int     shot;       // shots fired, counted: every other one's ring is turned
    int     dry_next;
    float   heat;       // 0..1
    int     last_shot;  // framenum
    int     cool_at;    // framenum the heat starts to drain
    int     vent_next;
    edict_t *puff[VENT_PUFFS];  // the vent's ring of fire, hidden between vents
    int     vent_at;    // framenum of the last vent
    float   vent_r;     // how far that one reached
    vec3_t  vent_pos;
} ars_over_t;

typedef struct {
    int     until;      // framenum the burn ends
    int     rate;       // damage a tick
    edict_t *by;
} ars_overburn_t;

static ars_over_t ars_ov[MAX_CLIENTS];
static ars_overburn_t ars_ob[MAX_CLIENTS];

static ars_over_t *ARS_Ov(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_ov[c] : NULL;
}

static bool ARS_OverOwns(edict_t *ent)
{
    return ARS_GunOn("overburn") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_OverInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_OverOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Chaingun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_Chaingun, before it looks at the fire button.
void ARS_OverThink(edict_t *ent)
{
    ars_over_t *r = ARS_Ov(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_OverOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

// ars_saw.c ARS_SawRun: the top run speed this gun gives its holder now (0 = none).
float ARS_OverRun(edict_t *ent)
{
    ars_over_t *r = ARS_Ov(ent);

    if (!r || !ARS_OverInHand(ent) || r->heat < OVER_WARM)
        return 0;
    return r->heat >= OVER_HOT ? OVER_RUN_HOT : OVER_RUN_WARM;
}

static bool ARS_OverHas(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Shells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !it || ent->client->pers.inventory[ITEM_INDEX(it)] >= n;
}

static bool ARS_OverPay(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Shells");

    if (!ARS_OverHas(ent, n))
        return false;
    if (!((int)dmflags->value & DF_INFINITE_AMMO) && it)
        ent->client->pers.inventory[ITEM_INDEX(it)] -= n;
    return true;
}

static void ARS_OverSparks(vec3_t pos, const vec3_t dir)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPARKS);
    gi.WritePosition(pos);
    gi.WriteDir(dir);
    gi.multicast(pos, MULTICAST_PVS);
}

static void ARS_OverCentre(edict_t *e, vec3_t out)
{
    VectorAdd(e->mins, e->maxs, out);
    VectorMA(e->s.origin, 0.5f, out, out);
}

static bool ARS_OverTarget(edict_t *e)
{
    return e->inuse && e->client && e->health > 0 && e->takedamage && e->solid != SOLID_NOT && !G_IsObserver(e);
}

// ars_status.c, the end of each client's frame, for everybody: the slight burn the pellets left,
// and the burst of a victim who dies under it.
void ARS_OverBurnFrame(edict_t *ent)
{
    ars_overburn_t *b;
    ars_over_t *r;
    edict_t *o;
    vec3_t pos, c, up = { 0, 0, 1 };
    int n = ent - g_edicts - 1, i;

    if (!ent->client || n < 0 || n >= MAX_CLIENTS || !(b = &ars_ob[n])->until)
        return;
    ARS_OverCentre(ent, pos);
    if (ent->health < 1) {
        // dead with the burn on: under a hot gun they go up, and those near catch fire
        r = (b->by && b->by->inuse) ? ARS_Ov(b->by) : NULL;
        b->until = 0;
        if (!r || r->heat < OVER_HOT)
            return;
        gi.WriteByte(svc_temp_entity);
        gi.WriteByte(TE_EXPLOSION1);
        gi.WritePosition(pos);
        gi.multicast(pos, MULTICAST_PHS);
        ARS_FuelIgnite(pos, BURST_R, b->by);
        for (i = 1, o = g_edicts + 1; i <= game.maxclients; i++, o++) {
            if (o == ent || o == b->by || !ARS_OverTarget(o))
                continue;
            ARS_OverCentre(o, c);
            if (Distance(c, pos) > BURST_R || gi.trace(pos, NULL, NULL, c, ent, MASK_SOLID).fraction < 1)
                continue;
            ARS_Afflict(o, b->by, ARS_FIRE);
        }
        return;
    }
    if (level.framenum >= b->until || ent->waterlevel >= 2 || !b->by || !b->by->inuse) {
        b->until = 0;       // burnt out, or put out by water
        return;
    }
    if ((b->until - level.framenum) % BURN_TICK)
        return;
    ARS_OverSparks(pos, up);
    ARS_FuelIgnite(pos, 40, b->by);
    T_Damage(ent, b->by, b->by, vec3_origin, pos, vec3_origin, b->rate, 0, DAMAGE_NO_KNOCKBACK | DAMAGE_NO_ARMOR, MOD_SSHOTGUN);
}

// One pellet's burn added to a victim: more the closer they stand, doubled again from a hot gun.
static void ARS_OverBurn(edict_t *e, edict_t *by, float dist, bool hot)
{
    ars_overburn_t *b;
    int n = e - g_edicts - 1;
    float k;

    if (!e->client || n < 0 || n >= MAX_CLIENTS)
        return;
    b = &ars_ob[n];
    k = dist <= BURN_NEAR ? 2 : dist >= BURN_FAR ? 1 : 2 - (dist - BURN_NEAR) / (BURN_FAR - BURN_NEAR);
    if (hot)
        k *= 2;
    if (level.framenum >= b->until)
        b->rate = 0;
    b->rate += (int)(k + 0.5f);
    if (b->rate > BURN_MAX)
        b->rate = BURN_MAX;
    b->until = level.framenum + BURN_FRAMES;
    b->by = by;
}

static bool ARS_PuffIs(edict_t *ent, edict_t *p)
{
    return p && p->inuse && p->owner == ent && p->classname && !strcmp(p->classname, "ars_vent");
}

// The vent's ring of fire, drawn: balls of flame moving outward for a few frames, then hidden.
static void ARS_OverRing(edict_t *ent, ars_over_t *r)
{
    int age = level.framenum - r->vent_at, i;
    edict_t *p;
    float a, d;

    for (i = 0; i < VENT_PUFFS; i++) {
        p = r->puff[i];
        if (!r->vent_at || age >= VENT_SHOWN) {
            if (ARS_PuffIs(ent, p) && !(p->svflags & SVF_NOCLIENT)) {
                p->svflags |= SVF_NOCLIENT;
                gi.linkentity(p);
            }
            continue;
        }
        if (!ARS_PuffIs(ent, p)) {      // a map change or a reused slot leaves a stale pointer
            p = r->puff[i] = G_Spawn();
            p->classname = "ars_vent";
            p->owner = ent;
            p->movetype = MOVETYPE_NONE;
            p->solid = SOLID_NOT;
            p->s.modelindex = gi.modelindex(OVER_SPRITE);
        }
        a = i * 2 * (float)M_PI / VENT_PUFFS;
        d = r->vent_r * (age + 1) / VENT_SHOWN;
        VectorCopy(r->vent_pos, p->s.origin);
        p->s.origin[0] += cosf(a) * d;
        p->s.origin[1] += sinf(a) * d;
        p->s.frame = age;
        p->s.effects = EF_HYPERBLASTER;     // its light
        p->svflags &= ~SVF_NOCLIENT;
        gi.linkentity(p);
    }
}

// Vent: the heat leaves as flame around the shooter.
static void ARS_OverVent(edict_t *ent, ars_over_t *r)
{
    float reach = VENT_R * r->heat, dist;
    edict_t *e;
    vec3_t pos, c, d;
    int i, dmg;

    ARS_OverCentre(ent, pos);
    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (e == ent || !ARS_OverTarget(e))
            continue;
        ARS_OverCentre(e, c);
        dist = Distance(c, pos) - 16;
        if (dist < 0)
            dist = 0;
        if (dist >= reach || gi.trace(pos, NULL, NULL, c, ent, MASK_SOLID).fraction < 1)
            continue;
        dmg = (int)(VENT_DAMAGE * r->heat * (1 - dist / reach));
        VectorSubtract(c, pos, d);
        VectorNormalize(d);
        if (dmg > 0)
            T_Damage(e, ent, ent, d, c, vec3_origin, dmg, 30, 0, MOD_SSHOTGUN);
        if (e->inuse && e->health > 0)
            ARS_Afflict(e, ent, ARS_FIRE);
    }
    ARS_FuelIgnite(pos, reach, ent);
    r->vent_at = level.framenum;
    r->vent_r = reach;
    VectorCopy(pos, r->vent_pos);
    r->heat = 0;
    r->vent_next = level.framenum + VENT_WAIT;
    gi.sound(ent, CHAN_AUTO, gi.soundindex(OVER_SOUND_VENT), 1, ATTN_NORM, 0);
}

// One shot of a burst: five pellets in their fixed places around the aim.
static void ARS_OverFire(edict_t *ent, ars_over_t *r, vec3_t eye, vec3_t forward, vec3_t right, vec3_t up)
{
    bool hot = r->heat >= OVER_HOT;
    int damage = hot ? OVER_DAMAGE_HOT : r->heat >= OVER_WARM ? OVER_DAMAGE_WARM : OVER_DAMAGE_COLD, i;
    vec3_t dir, end;
    trace_t tr;
    float a, x, y;

    for (i = 0; i < OVER_PELLETS; i++) {
        if (i < 4) {
            // every other shot's ring is turned an eighth, so a burst fills the circle
            a = i * (float)M_PI / 2 + ((r->shot & 1) ? (float)M_PI / 4 : 0);
            x = cosf(a) * OVER_RING;
            y = sinf(a) * OVER_RING;
        } else
            x = y = 0;
        VectorMA(forward, x, right, dir);
        VectorMA(dir, y, up, dir);
        VectorNormalize(dir);
        VectorMA(eye, 8192, dir, end);
        tr = gi.trace(eye, NULL, NULL, end, ent, MASK_SHOT);
        if (tr.fraction >= 1 || (tr.surface && (tr.surface->flags & SURF_SKY)))
            continue;
        if (tr.ent && tr.ent->takedamage) {
            ARS_OverSparks(tr.endpos, tr.plane.normal);     // the victim flares where it lands
            if (ARS_OverTarget(tr.ent))
                ARS_OverBurn(tr.ent, ent, Distance(eye, tr.endpos), hot);
            T_Damage(tr.ent, ent, ent, dir, tr.endpos, tr.plane.normal, damage, 6, DAMAGE_BULLET, MOD_SSHOTGUN);
        } else {
            gi.WriteByte(svc_temp_entity);
            gi.WriteByte(TE_GUNSHOT);
            gi.WritePosition(tr.endpos);
            gi.WriteDir(tr.plane.normal);
            gi.multicast(tr.endpos, MULTICAST_PVS);
            if (hot)
                ARS_FuelIgnite(tr.endpos, 24, ent);
        }
    }
}

// Once a server frame for each person, whatever gun they hold: the heat drains in the background.
void ARS_OverFrame(edict_t *ent)
{
    ars_over_t *r = ARS_Ov(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye;
    bool attack, use, press, dry = false;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    press = use && !r->use_was;
    r->use_was = use;
    ARS_OverRing(ent, r);
    if (r->heat > 0) {
        if (ent->waterlevel >= 2)
            r->heat = 0;        // water empties it
        else if (level.framenum >= r->cool_at)
            r->heat -= OVER_COOL * FRAMETIME;
        if (r->heat < 0)
            r->heat = 0;
    }
    if (level.intermission_framenum || !ARS_OverInHand(ent)) {
        r->burst = 0;
        return;
    }
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    // A press starts a burst, and a burst once started runs to its end: more shots the hotter the gun
    // was at the press, each one heating it further, so a hot burst can end with the shooter on fire.
    if (attack && !r->burst && level.framenum >= r->next) {
        if (ARS_OverHas(ent, OVER_SHELLS)) {
            r->burst = r->heat >= OVER_HOT ? OVER_BURST_HOT : r->heat >= OVER_WARM ? OVER_BURST_WARM : OVER_BURST_COLD;
            r->burst_next = level.framenum;
        } else
            dry = true;
    }
    if (r->burst && level.framenum >= r->burst_next) {
        if (ARS_OverPay(ent, OVER_SHELLS)) {
            r->burst--;
            r->burst_next = level.framenum + OVER_BURST_GAP;
            r->next = level.framenum + OVER_REFIRE;
            ARS_OverFire(ent, r, eye, forward, right, up);
            r->shot++;
            r->heat += OVER_HEAT_SHOT;
            r->cool_at = level.framenum + OVER_COOL_WAIT;
            if (r->heat >= 0.999f) {    // too hot: the shooter is on fire, and the gun goes on firing
                r->heat = 1;
                r->cool_at = level.framenum + OVER_COOL_WAIT_FULL;
                ARS_Afflict(ent, ent, ARS_FIRE);
            }
            // Two sounds at once, a shot: its own report, and under it the super shotgun's, which comes
            // with that gun's muzzle flash (our own alone was not punchy enough).  Ours is on no fixed
            // channel, so the shots of a burst ring over each other.
            gi.sound(ent, CHAN_AUTO, gi.soundindex(OVER_SOUND_FIRE), 1, ATTN_NORM, 0);
            gi.WriteByte(svc_muzzleflash);
            gi.WriteShort(ent - g_edicts);
            gi.WriteByte(MZ_SSHOTGUN | (cl->silencer_shots ? MZ_SILENCED : 0));
            gi.multicast(ent->s.origin, MULTICAST_PVS);
            cl->kick_angles[0] = -4 - 3 * r->heat;      // it kicks, harder the hotter
            VectorScale(forward, -3, cl->kick_origin);
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        } else {
            r->burst = 0;   // out of shells in the middle of it
            dry = true;
        }
    } else if (press && level.framenum >= r->vent_next) {
        if (r->heat >= VENT_MIN)
            ARS_OverVent(ent, r);
        else
            dry = true;     // nothing to vent
    }
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: heat.
int ARS_OverGauge(edict_t *ent, const char **label)
{
    ars_over_t *r = ARS_Ov(ent);

    if (!r || !ARS_OverInHand(ent))
        return -1;
    *label = r->heat >= 1 ? "BURNING" : "HEAT";
    return r->heat >= 1 ? 10 : (int)(r->heat * 10 + 0.5f);
}

bool ARS_OverAmmo(edict_t *ent)
{
    return ARS_OverHas(ent, OVER_SHELLS);
}

void ARS_OverPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("overburn")) {
        gi.modelindex(OVER_SPRITE);
        gi.soundindex(OVER_SOUND_FIRE);
        gi.soundindex(OVER_SOUND_VENT);
    }
}

// A player leaves or starts a new life: a cold gun, and no burn on them.
void ARS_OverClear(edict_t *ent)
{
    ars_over_t *r = ARS_Ov(ent);
    int n = ent - g_edicts - 1, i;

    if (r) {
        for (i = 0; i < VENT_PUFFS; i++)
            if (ARS_PuffIs(ent, r->puff[i]))
                G_FreeEdict(r->puff[i]);
        memset(r, 0, sizeof(*r));
    }
    if (n >= 0 && n < MAX_CLIENTS)
        memset(&ars_ob[n], 0, sizeof(ars_ob[n]));
}
