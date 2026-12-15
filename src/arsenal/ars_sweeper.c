/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_sweeper.c -- key 2: the Skeet Sweeper, an explosive shotgun (first version, 2026-12-13;
// called the Riveter until that name went to the spike gun, ars_flare.c).
// The ETF Rifle stands in as the inventory item only; under `arsenal 1` it never fires for a person
// (bots keep the stock gun).  With "sweeper" in `arsenal_off` the ETF Rifle is the fork's, untouched.
//
// Primary: a few pellets that hit at once; every one explodes where it lands, on a player or a wall,
// as a rocket does.  The explosions hurt whoever is near, the shooter too (at half), so it is no gun for point-blank.  A
// target that is in the air takes more, from the pellet and from its burst.
// Alt-fire (the +use button), Skeet: goes off at once where the shooter aims, within a short reach,
// and throws every player near it straight up, for little damage; the primary then bursts on them in
// the air.  Aimed at the shooter's own feet it is a jump.
// A player Skeet throws wears a clay-coloured shell until they land: the clay pigeon.
// It fires in pairs: two shots close together, then a pause (it is a strong gun).
// It runs on shells.
//
// Every number is a draft for play testing.

#include "../g_local.h"
#include "arsenal.h"

#define PELLET_COUNT         3       // pellets a shot: few, each a real explosion
#define PELLET_DAMAGE       4       // a pellet that hits a player
#define PELLET_BURST        8       // its explosion, at the centre: 12 a pellet, 36 a full shot on the ground (was 20 / 60)
#define PELLET_BURST_R       100.0f
#define PELLET_AIR          2.5f    // times as much on a target in the air: 30 a pellet, 90 a shot, as before -- the
                                    // ground was cut so that Skeet and the shot in the air are the way to kill with it
#define PELLET_SPREAD        450
#define PELLET_REFIRE        3       // server frames between the two shots of a pair
#define PELLET_PAUSE         10      // and after the second, before the next pair
#define PELLET_PAIR          2
#define PELLET_SHELLS        1
#define PELLET_RANGE         8192.0f
#define SKEET_RANGE         400.0f  // how far away it can go off
#define SKEET_R             90.0f   // players this near it go up
#define SKEET_UP            560     // their speed upward
#define SKEET_KEEP          0.3f    // share of their sideways speed they keep: straight up (the shooter keeps all)
#define SKEET_DAMAGE        10
#define SKEET_REFIRE        15      // server frames between charges
#define SKEET_SHELLS        2
#define PELLET_SOUND_FIRE    "weapons/sshotf1b.wav"
#define SKEET_SOUND_FIRE    "weapons/grenlf1a.wav"
#define SWEEP_SHELL_TIME    20      // server frames at most the clay shell stays on a player Skeet threw; landing ends it
#define SWEEP_SHELL_MIN     3       // and at least, so leaving the floor is not mistaken for landing
#define SKEET_SOUND_THROW   "weapons/grenlb1b.wav"
#define SKEET_SOUND_LAUNCH  "arsenal/skeet_launch.wav" // our own, in the client pack: an enemy leaves the floor (silent without it)

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_SweeperThink
    int     next;       // framenum the next shot may leave
    int     shots;      // of the pair so far
    int     last;       // framenum of the last shot
    int     skeet_next;
    int     dry_next;
} ars_sweeper_t;

static ars_sweeper_t ars_rv[MAX_CLIENTS];
static int ars_clay[MAX_CLIENTS];     // framenum the clay shell on this player ends


static ars_sweeper_t *ARS_Rv(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_rv[c] : NULL;
}

static bool ARS_SweeperOwns(edict_t *ent)
{
    return ARS_GunOn("sweeper") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_SweeperInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_SweeperOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "ETF Rifle") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_ETF_Rifle, before it looks at the fire button: the press is kept for the Skeet Sweeper
// and taken from the stand-in, which therefore never fires.
void ARS_SweeperThink(edict_t *ent)
{
    ars_sweeper_t *r = ARS_Rv(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_SweeperOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

// Take `n` shells.  False = not enough (nothing is taken).
static bool ARS_SweeperPay(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Shells");
    int idx;

    if (((int)dmflags->value & DF_INFINITE_AMMO) || !it)
        return true;
    idx = ITEM_INDEX(it);
    if (ent->client->pers.inventory[idx] < n)
        return false;
    ent->client->pers.inventory[idx] -= n;
    return true;
}

// Skeet threw somebody: they are the clay pigeon, and show it until they land.
static void ARS_SweeperMark(edict_t *e, edict_t *by)
{
    int c = e - g_edicts - 1;

    if (e != by && e->client && c >= 0 && c < MAX_CLIENTS)
        ars_clay[c] = level.framenum + SWEEP_SHELL_TIME;
}

// ars_status.c, the end of each client's frame, after the game set their effects: the clay shell.
// Quake 2 has no free shell colour: the mission pack's grey-green "half damage" shell with red added
// comes out (1, 0.59, 0.45), a salmon pink, the nearest there is to clay (orange-yellow was tried first).
void ARS_SweeperShell(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    if (!ent->client || c < 0 || c >= MAX_CLIENTS || level.framenum >= ars_clay[c])
        return;
    if (ent->health < 1 || ((ent->groundentity || ent->waterlevel >= 2) &&
                            level.framenum > ars_clay[c] - SWEEP_SHELL_TIME + SWEEP_SHELL_MIN)) {
        ars_clay[c] = 0;    // down again, or dead
        return;
    }
    ent->s.effects |= EF_COLOR_SHELL;
    ent->s.renderfx |= RF_SHELL_HALF_DAM | RF_SHELL_RED;
}

static bool ARS_InAir(edict_t *e)
{
    return e->client && !e->groundentity && e->waterlevel < 2 && !ARS_Sliding(e);  // a slider hovers: not a clay pigeon
}

// A burst is a real explosion, the rocket launcher's (small pops of fire and sparks were tried first
// and were not explosive enough).
static void ARS_PelletPop(vec3_t pos)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte((gi.pointcontents(pos) & MASK_WATER) ? TE_ROCKET_EXPLOSION_WATER : TE_ROCKET_EXPLOSION);
    gi.WritePosition(pos);
    gi.multicast(pos, MULTICAST_PHS);
}

// One pellet: it hits at once along `dir` and bursts where it ends.
static void ARS_Pellet(edict_t *ent, vec3_t start, vec3_t dir)
{
    vec3_t end, pos, d, centre;
    edict_t *e = NULL;
    trace_t tr;
    float dist, points;

    VectorMA(start, PELLET_RANGE, dir, end);
    tr = gi.trace(start, NULL, NULL, end, ent, MASK_SHOT);
    if (tr.fraction >= 1 || (tr.surface && (tr.surface->flags & SURF_SKY)))
        return;
    VectorMA(tr.endpos, -8, dir, pos);      // just off whatever it hit: from inside a wall a burst reaches nobody
    if (tr.ent && tr.ent->takedamage) {
        T_Damage(tr.ent, ent, ent, dir, tr.endpos, tr.plane.normal,
                 (int)(PELLET_DAMAGE * (ARS_InAir(tr.ent) ? PELLET_AIR : 1) + 0.5f), 2, 0, MOD_SSHOTGUN);
    }
    while ((e = findradius(e, pos, PELLET_BURST_R + 40)) != NULL) {
        if (!e->takedamage)
            continue;
        VectorAdd(e->mins, e->maxs, centre);
        VectorMA(e->s.origin, 0.5f, centre, centre);
        VectorSubtract(centre, pos, d);
        dist = VectorLength(d) - 16;        // a player has a body: measured to about its skin
        if (dist < 0)
            dist = 0;
        if (dist >= PELLET_BURST_R || gi.trace(pos, NULL, NULL, centre, NULL, MASK_SOLID).fraction < 1)
            continue;
        points = PELLET_BURST * (1 - dist / PELLET_BURST_R);
        if (ARS_InAir(e))
            points *= PELLET_AIR;
        if (e == ent)
            points *= 0.5f;
        if (points < 1)
            continue;
        T_Damage(e, ent, ent, d, centre, vec3_origin, (int)(points + 0.5f), (int)points, DAMAGE_RADIUS, MOD_SSHOTGUN);
    }
    ARS_FuelIgnite(pos, PELLET_BURST_R * 0.6f, ent);     // a burst is fire: it lights fuel
    ARS_PelletPop(pos);
}

// Skeet throws a player up: little damage, most of their sideways speed gone, so they hang as a target.
static void ARS_SkeetThrow(edict_t *e, edict_t *by, vec3_t from)
{
    vec3_t d;

    if (e != by) {
        ARS_SweeperMark(e, by);
        VectorSubtract(e->s.origin, from, d);
        T_Damage(e, by, by, d, e->s.origin, vec3_origin, SKEET_DAMAGE, 0, DAMAGE_RADIUS, MOD_SSHOTGUN);
        if (e->health <= 0)
            return;
        e->velocity[0] *= SKEET_KEEP;
        e->velocity[1] *= SKEET_KEEP;
        gi.sound(e, CHAN_AUTO, gi.soundindex(SKEET_SOUND_LAUNCH), 1, ATTN_NORM, 0);   // an enemy thrown, never the shooter's own jump
    }
    if (e->velocity[2] < SKEET_UP)
        e->velocity[2] = SKEET_UP;
    e->groundentity = NULL;
}

static void ARS_SkeetSparks(vec3_t pos, int count)
{
    vec3_t up = { 0, 0, 1 };

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_WELDING_SPARKS);
    gi.WriteByte(count);
    gi.WritePosition(pos);
    gi.WriteDir(up);
    gi.WriteByte(0xe2);
    gi.multicast(pos, MULTICAST_PVS);
}

// Skeet goes off at once where the shooter aims: on the floor, a wall or a player under the crosshair,
// or in the air at the end of its reach.  (A lobbed charge was clunky; a wave along the floor could not
// be fired down on people or from the air.)  Everybody near it goes up; the shooter too, as a jump.
static void ARS_SkeetFire(edict_t *ent, vec3_t eye, vec3_t forward)
{
    vec3_t end, pos, centre;
    edict_t *e = NULL;
    trace_t tr;

    VectorMA(eye, SKEET_RANGE, forward, end);
    tr = gi.trace(eye, NULL, NULL, end, ent, MASK_SHOT);
    VectorMA(tr.endpos, tr.fraction < 1 ? -4 : 0, forward, pos);    // just off what it hit
    while ((e = findradius(e, pos, SKEET_R + 40)) != NULL) {
        if (!e->client || e->health <= 0 || !e->takedamage)
            continue;
        VectorAdd(e->mins, e->maxs, centre);
        VectorMA(e->s.origin, 0.5f, centre, centre);
        if (Distance(centre, pos) - 16 > SKEET_R)
            continue;
        if (e != tr.ent && gi.trace(pos, NULL, NULL, centre, NULL, MASK_SOLID).fraction < 1)
            continue;
        ARS_SkeetThrow(e, ent, pos);
    }
    ARS_SkeetSparks(pos, 40);
    gi.positioned_sound(pos, world, CHAN_AUTO, gi.soundindex(SKEET_SOUND_THROW), 1, ATTN_NORM, 0);
}

// Once a server frame for each person.
void ARS_SweeperFrame(edict_t *ent)
{
    ars_sweeper_t *r = ARS_Rv(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye, dir;
    bool attack, use, dry = false;
    int i;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    if (level.intermission_framenum || !ARS_SweeperInHand(ent))
        return;
    use = (cl->buttons & BUTTON_USE) != 0;
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    if (attack && level.framenum >= r->next) {
        if (ARS_SweeperPay(ent, PELLET_SHELLS)) {
            if (level.framenum - r->last > PELLET_PAUSE)
                r->shots = 0;       // a single shot long ago is no half pair
            r->last = level.framenum;
            if (++r->shots >= PELLET_PAIR) {
                r->shots = 0;
                r->next = level.framenum + PELLET_PAUSE;
            } else
                r->next = level.framenum + PELLET_REFIRE;
            for (i = 0; i < PELLET_COUNT; i++) {
                VectorMA(forward, crandom() * PELLET_SPREAD / 8192.0f, right, dir);
                VectorMA(dir, crandom() * PELLET_SPREAD / 8192.0f, up, dir);
                VectorNormalize(dir);
                ARS_Pellet(ent, eye, dir);
                if (!ent->inuse || ent->health <= 0)
                    break;      // their own bursts killed them
            }
            gi.sound(ent, CHAN_WEAPON, gi.soundindex(PELLET_SOUND_FIRE), 1, ATTN_NORM, 0);
            gi.WriteByte(svc_muzzleflash);
            gi.WriteShort(ent - g_edicts);
            gi.WriteByte(MZ_SSHOTGUN | (ent->client->silencer_shots ? MZ_SILENCED : 0));
            gi.multicast(ent->s.origin, MULTICAST_PVS);
            cl->kick_angles[0] = -3;
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        } else
            dry = true;
    } else if (use && !attack && level.framenum >= r->skeet_next) {
        if (ARS_SweeperPay(ent, SKEET_SHELLS)) {
            r->skeet_next = level.framenum + SKEET_REFIRE;
            gi.sound(ent, CHAN_WEAPON, gi.soundindex(SKEET_SOUND_FIRE), 1, ATTN_NORM, 0);
            ARS_SkeetFire(ent, eye, forward);
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        } else
            dry = true;
    }
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: Skeet getting ready again.
int ARS_SweeperGauge(edict_t *ent, const char **label)
{
    ars_sweeper_t *r = ARS_Rv(ent);
    int left;

    if (!r || !ARS_SweeperInHand(ent))
        return -1;
    left = r->skeet_next - level.framenum;
    *label = "SKEET";
    return left <= 0 ? 10 : 10 - (left * 10 + SKEET_REFIRE - 1) / SKEET_REFIRE;
}

// Shells for a shot (ars_select.c: a gun with no ammo cannot be chosen).
bool ARS_SweeperAmmo(edict_t *ent)
{
    const gitem_t *it = FindItem("Shells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !it || ent->client->pers.inventory[ITEM_INDEX(it)] >= PELLET_SHELLS;
}

void ARS_SweeperPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("sweeper"))
{
        gi.soundindex(SKEET_SOUND_THROW);
        gi.soundindex(SKEET_SOUND_LAUNCH);
    }
}

void ARS_SweeperClear(edict_t *ent)
{
    ars_sweeper_t *r = ARS_Rv(ent);

    if (r)
        memset(r, 0, sizeof(*r));
}
