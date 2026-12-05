/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_prefiredrill.c -- the pre-fire drill (ig_prefiredrill 1; Billy, 2026-12-05: to watch a defender
// fire at our flag ahead of an attacker running at it, IG-60).
//
// CTF, a bot a side. Red defends: it cannot die and always holds a rocket launcher with rockets (the brain
// makes it a defender, libvar ig_prefiredrill). Blue runs at red's flag, with a rocket launcher it does not
// fire (the brain holds its fire), so it is armed and goes straight for the flag. Its first run is the long
// one from its own base; on the way, spots 800-1100 units from red's flag that it passes heading for it are
// kept (up to 8), and every later run starts at one of them, picked at random. A run ends when the runner
// dies, gets 1.5 s with the flag (a kill then counts "killed at the flag"; the flag goes back to its stand and
// the runner keeps nothing) or after 15 s;
// the result is announced ("pre-fire drill: run 5: killed -- 3 of 5 killed") and logged (igprefiredrill).
// Red is kept fully stocked (railgun, body armor, health too) and takes no item detours (brain), so it
// stays in its flag room. Off: nothing here runs. A drill for watching; no effect on play once off.

#include "g_local.h"
#include "ig/ig.h"

#define IG_PFD_SPOTS    8

static struct {
    vec3_t  origin[IG_PFD_SPOTS], angles[IG_PFD_SPOTS];
    int     nspots;
    int     runs, killed, took, timeout;
    int     tookframe[MAX_CLIENTS];   // it has the flag since: 1.5 s to kill it at the stand
    int     runframe[MAX_CLIENTS];
    bool    alive[MAX_CLIENTS], pending[MAX_CLIENTS];
    int     lastframe;
} igpfd;

static void IG_PFDGive(edict_t *e)
{
    const gitem_t *rl = FindItemByClassname("weapon_rocketlauncher"), *rockets = FindItemByClassname("ammo_rockets");

    if (rl && !e->client->pers.inventory[ITEM_INDEX(rl)])
        e->client->pers.inventory[ITEM_INDEX(rl)] = 1;
    if (rockets && e->client->pers.inventory[ITEM_INDEX(rockets)] < 25)
        e->client->pers.inventory[ITEM_INDEX(rockets)] = 50;
}

/* the defender wants nothing (the arm-up's top-ups would take it out of the room): a railgun and slugs,
 * body armor, full health, on top of the rocket launcher; no other weapon (pre-fire uses those two) */
static void IG_PFDStock(edict_t *e)
{
    const gitem_t *rg = FindItemByClassname("weapon_railgun"), *slugs = FindItemByClassname("ammo_slugs");
    const gitem_t *body = FindItemByClassname("item_armor_body");

    static const char *const other[] = { "weapon_shotgun", "weapon_supershotgun", "weapon_machinegun", "weapon_chaingun",
        "weapon_grenadelauncher", "ammo_grenades", "weapon_hyperblaster", "weapon_bfg", NULL };
    const gitem_t *it;
    int k;

    IG_PFDGive(e);
    for (k = 0; other[k]; k++)   // only the two pre-fire weapons to choose from
        if ((it = FindItemByClassname(other[k])) != NULL && e->client->pers.inventory[ITEM_INDEX(it)]) {
            e->client->pers.inventory[ITEM_INDEX(it)] = 0;
            if (e->client->pers.weapon == it)
                e->client->newweapon = FindItemByClassname("weapon_rocketlauncher");
        }
    if (rg)
        e->client->pers.inventory[ITEM_INDEX(rg)] = 1;
    if (slugs && e->client->pers.inventory[ITEM_INDEX(slugs)] < 25)
        e->client->pers.inventory[ITEM_INDEX(slugs)] = 50;
    if (body && e->client->pers.inventory[ITEM_INDEX(body)] < 100)
        e->client->pers.inventory[ITEM_INDEX(body)] = 100;
    if (e->health < e->max_health)
        e->health = e->max_health;
}

static edict_t *IG_PFDRedFlag(void)
{
    edict_t *f = NULL;

    while ((f = G_Find(f, FOFS(classname), "item_flag_team1")) != NULL)
        if (!(f->spawnflags & DROPPED_ITEM))
            return f;
    return NULL;
}

static void IG_PFDTeleport(edict_t *ent, const vec3_t origin, const vec3_t angles)
{
    int i;

    IG_CapTimeVoid(ent);
    G_PlayerResetGrapple(ent);
    gi.unlinkentity(ent);
    VectorCopy(origin, ent->s.origin);
    VectorCopy(origin, ent->s.old_origin);
    VectorClear(ent->velocity);
    VectorClear(ent->client->oldvelocity);
    ent->groundentity = NULL;
    ent->client->ps.pmove.pm_time = 160 >> PM_TIME_SHIFT;
    ent->client->ps.pmove.pm_flags |= PMF_TIME_TELEPORT;
    ent->s.event = EV_PLAYER_TELEPORT;
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(angles[i] - ent->client->resp.cmd_angles[i]);
    VectorCopy(angles, ent->s.angles);
    VectorCopy(angles, ent->client->ps.viewangles);
    VectorCopy(angles, ent->client->v_angle);
    gi.linkentity(ent);
}

/* a new run: at a kept spot when there is one (else from where it is: the first, long run) */
static void IG_PFDStart(edict_t *ent, int c)
{
    int k;

    igpfd.runframe[c] = level.framenum;
    igpfd.pending[c] = false;
    if (!igpfd.nspots)
        return;
    k = Q_rand() % igpfd.nspots;
    IG_PFDTeleport(ent, igpfd.origin[k], igpfd.angles[k]);
}

static void IG_PFDEnd(edict_t *ent, int c, const char *how, int *count)
{
    (*count)++;
    igpfd.runs++;
    gi.bprintf(PRINT_HIGH, "pre-fire drill: run %d: %s -- %d of %d killed\n", igpfd.runs, how, igpfd.killed, igpfd.runs);
    gi.dprintf("igprefiredrill %d %.1f run %d %s killed %d took %d timeout %d spots %d\n", c, level.time,
               igpfd.runs, how, igpfd.killed, igpfd.took, igpfd.timeout, igpfd.nspots);
}

void IG_PrefireDrillFrame(void)
{
    const gitem_t *flag1;
    edict_t *flag, *e;
    vec3_t d;
    float dist;
    int i, k;

    if (!gi.cvar("ig_prefiredrill", "0", 0)->value || level.intermission_framenum || G_Ruleset() != RULESET_CTF)
        return;
    if (level.framenum < igpfd.lastframe)   // a new map: new spots, new tally
        memset(&igpfd, 0, sizeof(igpfd));
    igpfd.lastframe = level.framenum;
    flag1 = FindItemByClassname("item_flag_team1");
    flag = IG_PFDRedFlag();
    if (!flag || !flag1)
        return;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {
        e = g_edicts + 1 + i;
        if (!e->inuse || !e->client || !(e->flags & (FL_BOTCLIENT | FL_BOT)))
            continue;
        if (e->client->resp.ctf_team == CTF_TEAM1) {   // the defender: never dies, fully stocked (no errands)
            e->flags |= FL_GODMODE;
            if (e->health > 0)
                IG_PFDStock(e);
            continue;
        }
        if (e->client->resp.ctf_team != CTF_TEAM2)
            continue;
        // the runner
        if (e->health <= 0 || e->deadflag) {
            if (igpfd.alive[i] && igpfd.runframe[i])
                IG_PFDEnd(e, i, igpfd.tookframe[i] ? "killed at the flag" : "killed", &igpfd.killed);
            if (igpfd.tookframe[i])
                CTFResetFlag(CTF_TEAM1);   // its dropped flag: straight home
            igpfd.tookframe[i] = 0;
            igpfd.alive[i] = false;
            igpfd.pending[i] = true;
            continue;
        }
        if (!igpfd.alive[i]) {   // (re)spawned
            igpfd.alive[i] = true;
            IG_PFDGive(e);
            if (igpfd.pending[i] || !igpfd.runframe[i])
                IG_PFDStart(e, i);
            continue;
        }
        IG_PFDGive(e);
        if (e->client->pers.inventory[ITEM_INDEX(flag1)] && !igpfd.tookframe[i])
            igpfd.tookframe[i] = level.framenum;
        if (igpfd.tookframe[i] && level.framenum - igpfd.tookframe[i] > 1.5f * BASE_FRAMERATE) {
            // got away with it: the flag goes home, the runner goes again
            e->client->pers.inventory[ITEM_INDEX(flag1)] = 0;
            CTFResetFlag(CTF_TEAM1);
            igpfd.tookframe[i] = 0;
            IG_PFDEnd(e, i, "took the flag", &igpfd.took);
            IG_PFDStart(e, i);
            continue;
        }
        if (igpfd.tookframe[i])
            continue;
        if (level.framenum - igpfd.runframe[i] > 15 * BASE_FRAMERATE && igpfd.nspots) {
            IG_PFDEnd(e, i, "timed out", &igpfd.timeout);
            IG_PFDStart(e, i);
            continue;
        }
        // keep start spots: 800-1100 units out, on the ground, heading for the flag, 200 apart
        VectorSubtract(flag->s.origin, e->s.origin, d);
        dist = VectorNormalize(d);
        if (igpfd.nspots < IG_PFD_SPOTS && dist > 800 && dist < 1100 && e->groundentity && DotProduct(e->velocity, d) > 150) {
            for (k = 0; k < igpfd.nspots; k++)
                if (Distance(igpfd.origin[k], e->s.origin) < 200)
                    break;
            if (k == igpfd.nspots) {
                VectorCopy(e->s.origin, igpfd.origin[k]);
                igpfd.origin[k][2] += 2;
                vectoangles(d, igpfd.angles[k]);
                igpfd.angles[k][PITCH] = 0;
                igpfd.angles[k][ROLL] = 0;
                if (!igpfd.nspots++)
                    igpfd.runframe[i] = level.framenum;   // the long first run: its 15 s from here
                gi.dprintf("igprefiredrill spot %d at %.0f %.0f %.0f (%.0f from the flag)\n", k, e->s.origin[0], e->s.origin[1], e->s.origin[2], dist);
            }
        }
    }
}
