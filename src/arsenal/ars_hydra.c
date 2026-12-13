/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_hydra.c -- the Hydra, key 2's plain gun: a shotgun that grows barrels.
//
// Only under `arsenal 1`; with it off, or with "hydra" in `arsenal_off`, the Shotgun is the fork's,
// untouched.  The Shotgun is the stand-in and keeps its frames, refire and sounds; bots keep the stock gun.
//
// Primary: two barrels to start with.  A shot that hurts somebody adds two, up to HYDRA_MAX (2, 4, 6); a
// shot that hurts nobody drops it back to two.  Every barrel is a full charge of pellets and costs a shell.
// Alt-fire (the +use button), Choke: hold to tighten the spread, release to fire.  Fire pressed while
// choking fires with the choke reached so far.
// Every barrel throws out orange sparks, so the blast is seen and grows with the barrels.
// The shared gauge shows the barrels, and the choke while it is held.
//
// All numbers are drafts for play testing.

#include "../g_local.h"
#include "arsenal.h"

#define HYDRA_MIN           2       // barrels to start with
#define HYDRA_STEP          2       // barrels a hit adds
#define HYDRA_MAX           6
#define HYDRA_PELLETS       4       // pellets a barrel
#define HYDRA_DAMAGE        5       // a pellet: 20 a barrel, so 40 / 80 / 120 a shot when all land
#define HYDRA_SPREAD        500     // the stock shotgun's
#define HYDRA_CHOKE_SPREAD  100     // at full choke
#define HYDRA_CHOKE_TIME    1.0f    // seconds of holding to full choke
#define HYDRA_PUFFS         3       // puffs of sparks a barrel throws out
#define HYDRA_PENDING       1.5f    // seconds a released choke waits for the gun to come ready

typedef struct {
    int     barrels;        // 0 = not set yet, read as HYDRA_MIN
    bool    choking;
    int     start;          // framenum the choke began
    float   pending;        // choke of a released alt-fire, waiting for the gun
    int     pending_until;
} ars_hydra_t;

static ars_hydra_t ars_hy[MAX_CLIENTS];

static ars_hydra_t *ARS_Hy(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_hy[c] : NULL;
}

static bool ARS_HydraOwns(edict_t *ent)
{
    return ARS_GunOn("hydra") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_HoldsHydra(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Shotgun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

static float ARS_HydraChoke(ars_hydra_t *h)
{
    float c = (level.framenum - h->start) * FRAMETIME / HYDRA_CHOKE_TIME;

    return c > 1 ? 1 : c;
}

// Everybody else's health, to tell a shot that hurt somebody from one that did not.  Armor never takes
// a whole pellet, so a hit always shows here.
static int ARS_HydraHealth(edict_t *self)
{
    edict_t *e;
    int i, sum = 0;

    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++)
        if (e != self && e->inuse && e->client && e->takedamage && e->health > 0)
            sum += e->health;
    return sum;
}

// The blast, seen: each barrel throws a few puffs of orange sparks (the spread key's colour) out along
// its part of the cone, nearer and farther from the muzzle, so the shot looks like a burst of embers
// that is bigger with more barrels and narrower when choked.  For show: the pellets are fire_shotgun's.
// (Beam streaks were tried first and read as lasers.)
static void ARS_HydraBlast(edict_t *ent, vec3_t start, vec3_t forward, int spread)
{
    static const float dist[HYDRA_PUFFS] = { 36, 80, 140 };
    vec3_t ang, f, r, u, dir, pos;
    int i;

    vectoangles(forward, ang);
    AngleVectors(ang, f, r, u);
    for (i = 0; i < HYDRA_PUFFS; i++) {
        VectorScale(f, 8192, dir);
        VectorMA(dir, crandom() * spread, r, dir);
        VectorMA(dir, crandom() * spread, u, dir);
        VectorNormalize(dir);
        VectorMA(start, dist[i], dir, pos);
        if (gi.trace(start, NULL, NULL, pos, ent, MASK_SOLID).fraction < 1)
            continue;       // a wall is nearer than that
        gi.WriteByte(svc_temp_entity);
        gi.WriteByte(TE_SPARKS);    // read by the client as a position and a direction: orange particles, no sound
        gi.WritePosition(pos);
        gi.WriteDir(dir);
        gi.multicast(pos, MULTICAST_PVS);
    }
}

// p_weapon.c weapon_shotgun_fire, in place of its fire_shotgun.  `damage` and `kick` arrive as the stock
// shot's (4 and 8) times any quad, which is all that is taken from them.
bool ARS_HydraFire(edict_t *ent, vec3_t start, vec3_t forward, int damage, int kick)
{
    ars_hydra_t *h = ARS_Hy(ent);
    gclient_t *cl = ent->client;
    int n, i, spread, before, shells;
    float choke = 0;

    if (!h || !ARS_HydraOwns(ent))
        return false;
    if (h->barrels < HYDRA_MIN)
        h->barrels = HYDRA_MIN;
    if (h->choking) {
        choke = ARS_HydraChoke(h);
        h->choking = false;
    } else if (level.framenum < h->pending_until)
        choke = h->pending;
    h->pending_until = 0;
    spread = HYDRA_SPREAD - (int)((HYDRA_SPREAD - HYDRA_CHOKE_SPREAD) * choke);

    n = h->barrels;
    if (!((int)dmflags->value & DF_INFINITE_AMMO)) {
        shells = cl->pers.inventory[cl->ammo_index];
        if (n > shells)
            n = shells;
        cl->pers.inventory[cl->ammo_index] -= n - 1;    // the caller takes the first shell
    }
    before = ARS_HydraHealth(ent);
    for (i = 0; i < n; i++) {
        fire_shotgun(ent, start, forward, HYDRA_DAMAGE * (damage / 4), kick, spread, spread, HYDRA_PELLETS, MOD_SHOTGUN);
        ARS_HydraBlast(ent, start, forward, spread);
    }
    cl->kick_angles[0] = -1.0f - n;     // more barrels, more kick
    if (n >= HYDRA_MAX)                 // all six: one more bang on top
        gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/sshotf1b.wav"), 1, ATTN_NORM, 0);
    if (n > HYDRA_MIN) {                // and the bigger gun's bang on top of the caller's
        gi.WriteByte(svc_muzzleflash);
        gi.WriteShort(ent - g_edicts);
        gi.WriteByte(MZ_SSHOTGUN);
        gi.multicast(ent->s.origin, MULTICAST_PVS);
    }

    if (ARS_HydraHealth(ent) < before) {
        if (h->barrels < HYDRA_MAX) {
            h->barrels += HYDRA_STEP;
            gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/shotgr1b.wav"), 1, ATTN_NORM, 0);
        }
    } else {
        if (h->barrels > HYDRA_MIN)
            gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 0.6f, ATTN_NORM, 0);
        h->barrels = HYDRA_MIN;
    }
    return true;
}

// Once a server frame for each person: the alt-fire button.
void ARS_HydraFrame(edict_t *ent)
{
    ars_hydra_t *h = ARS_Hy(ent);
    gclient_t *cl;
    bool down;

    if (!h)
        return;
    cl = ent->client;
    if (ent->health < 1 || ent->deadflag) {     // a new life starts with the fewest barrels
        h->barrels = HYDRA_MIN;
        h->choking = false;
        return;
    }
    if (!ARS_HydraOwns(ent) || level.intermission_framenum || !ARS_HoldsHydra(ent)) {
        h->choking = false;
        return;
    }
    down = (cl->buttons & BUTTON_USE) != 0;
    if (down && !h->choking) {
        h->choking = true;
        h->start = level.framenum;
    } else if (!down && h->choking) {   // released: the shot goes off as soon as the gun is ready
        h->pending = ARS_HydraChoke(h);
        h->pending_until = level.framenum + (int)(HYDRA_PENDING * BASE_FRAMERATE);
        h->choking = false;
        cl->latched_buttons |= BUTTON_ATTACK;
    }
}

int ARS_HydraGauge(edict_t *ent, const char **label)
{
    static const char *const names[HYDRA_MAX + 1] = { "", "", "BARRELS 2", "", "BARRELS 4", "", "BARRELS 6" };
    ars_hydra_t *h = ARS_Hy(ent);
    int n;

    if (!h || !ARS_HydraOwns(ent) || !ARS_HoldsHydra(ent))
        return -1;
    if (h->choking) {
        *label = "CHOKE";
        return (int)(ARS_HydraChoke(h) * 10);
    }
    n = h->barrels < HYDRA_MIN ? HYDRA_MIN : h->barrels > HYDRA_MAX ? HYDRA_MAX : h->barrels;
    *label = names[n];
    return n * 10 / HYDRA_MAX;
}

void ARS_HydraClear(edict_t *ent)
{
    ars_hydra_t *h = ARS_Hy(ent);

    if (h)
        memset(h, 0, sizeof(*h));
}
