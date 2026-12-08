/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_fightstats.c -- fight counters for the `sv igstats` window, for tools/igbench.py
// (the CTF behaviour plan's B1, 2026-11-29: the baseline for arming up and fighting only when armed).
//
// It counts and never acts, like ig_stats.c: any mode, only while a window is open.
//
// Per client: spawns; spawns that got armed and the frames it took; the same for a heavy weapon (the
// strong ones without the super shotgun); deaths, and deaths before it was armed; fights started (the
// first damage dealt or taken after IG_FIGHT_QUIET frames of none) and of those, started unarmed.
// Per client and weapon (the weapon held): shots (PlayerNoise's weapon noise, one per fire), kills,
// fights started holding it. Per item: pickups by team.
//
// Armed (Billy, 2026-11-29): a strong weapon with ammo to fight -- the rocket launcher, railgun,
// chaingun, hyperblaster, BFG or super shotgun.

#include "g_local.h"
#include "ig/ig.h"

#define IG_FIGHT_QUIET  30      // frames with no damage either way before a hit starts a new fight
#define IG_FIGHT_ITEMS  256

typedef struct {
    int     spawns, armed, armedframes, heavy, heavyframes, deaths, deathsunarmed, fights, fightsunarmed;
    int     shots[IG_FIGHT_ITEMS], kills[IG_FIGHT_ITEMS], fightw[IG_FIGHT_ITEMS];
    // the life under way
    bool    alive, gotarmed, gotheavy;
    int     spawnframe, lastcombat;
} igf_cl_t;

static struct {
    bool        open;
    int         items[IG_FIGHT_ITEMS][3];   // pickups by team (0: none)
    int         health[4][3];               // health boxes by size (ig_healthcls), by team
    igf_cl_t    cl[MAX_CLIENTS];
} igf;

static int IG_FightIndex(const edict_t *ent)
{
    int i = ent - g_edicts - 1;

    return ent->client && i >= 0 && i < MAX_CLIENTS ? i : -1;
}

static int IG_Have(const edict_t *ent, const char *weapon, const char *ammo, int need)
{
    const gitem_t *w = FindItemByClassname(weapon), *a = FindItemByClassname(ammo);

    return w && a && ent->client->pers.inventory[ITEM_INDEX(w)] && ent->client->pers.inventory[ITEM_INDEX(a)] >= need;
}

/* armed: a strong weapon with ammo to fight; heavy: the same without the super shotgun */
static bool IG_Armed(const edict_t *ent, bool heavy)
{
    return IG_Have(ent, "weapon_rocketlauncher", "ammo_rockets", 5) || IG_Have(ent, "weapon_railgun", "ammo_slugs", 5) ||
           IG_Have(ent, "weapon_chaingun", "ammo_bullets", 50) || IG_Have(ent, "weapon_hyperblaster", "ammo_cells", 50) ||
           IG_Have(ent, "weapon_bfg", "ammo_cells", 50) || (!heavy && IG_Have(ent, "weapon_supershotgun", "ammo_shells", 10));
}

static int IG_HeldWeapon(const edict_t *ent)
{
    int w = ent->client->pers.weapon ? ITEM_INDEX(ent->client->pers.weapon) : 0;

    return w > 0 && w < IG_FIGHT_ITEMS ? w : 0;
}

static bool IG_FightAlive(const edict_t *e)
{
    return e->inuse && e->client && e->health > 0 && !e->deadflag && e->movetype != MOVETYPE_NOCLIP;
}

void IG_FightStatsReset(void)
{
    int i;

    memset(&igf, 0, sizeof(igf));
    igf.open = true;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {     // lives under way count from now
        edict_t *e = g_edicts + 1 + i;

        if (IG_FightAlive(e)) {     // a life under way: counted as a spawn now, armed if it already is
            igf_cl_t *c = &igf.cl[i];

            c->alive = true;
            c->spawns = 1;
            c->spawnframe = level.framenum;
            if ((c->gotarmed = IG_Armed(e, false)))
                c->armed = 1;
            if ((c->gotheavy = IG_Armed(e, true)))
                c->heavy = 1;
        }
    }
}

void IG_FightStatsFrame(void)
{
    int i;

    if (!igf.open || level.intermission_framenum)
        return;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {
        edict_t *e = g_edicts + 1 + i;
        igf_cl_t *c = &igf.cl[i];
        bool alive = IG_FightAlive(e);

        if (alive && !c->alive) {           // a spawn
            c->spawns++;
            c->spawnframe = level.framenum;
            c->gotarmed = c->gotheavy = false;
        }
        if (!alive && c->alive) {           // a death (or a leave)
            c->deaths++;
            if (!c->gotarmed)
                c->deathsunarmed++;
        }
        c->alive = alive;
        if (!alive)
            continue;
        if (!c->gotarmed && IG_Armed(e, false)) {
            c->gotarmed = true;
            c->armed++;
            c->armedframes += level.framenum - c->spawnframe;
        }
        if (!c->gotheavy && IG_Armed(e, true)) {
            c->gotheavy = true;
            c->heavy++;
            c->heavyframes += level.framenum - c->spawnframe;
        }
    }
}

/* p_weapon.c, PlayerNoise: a weapon fired */
void IG_FightShot(edict_t *ent)
{
    int i = IG_FightIndex(ent);

    if (!igf.open || i < 0 || level.intermission_framenum)
        return;
    igf.cl[i].shots[IG_HeldWeapon(ent)]++;
}

static void IG_FightStart(edict_t *ent)
{
    int i = IG_FightIndex(ent);
    igf_cl_t *c;

    if (i < 0)
        return;
    c = &igf.cl[i];
    if (!c->lastcombat || level.framenum - c->lastcombat > IG_FIGHT_QUIET) {
        c->fights++;
        c->fightw[IG_HeldWeapon(ent)]++;
        if (!IG_Armed(ent, false))
            c->fightsunarmed++;
    }
    c->lastcombat = level.framenum;
}

/* g_combat.c, T_Damage: damage landed on a player by another */
void IG_FightDamage(edict_t *targ, edict_t *attacker, int take)
{
    if (!igf.open || take <= 0 || level.intermission_framenum || !targ->client || !attacker || !attacker->client || targ == attacker)
        return;
    IG_FightStart(attacker);
    IG_FightStart(targ);
}

/* p_client.c, ClientObituary: a player killed by another, credited to the attacker's weapon */
void IG_FightKill(edict_t *self, edict_t *attacker)
{
    int i = attacker ? IG_FightIndex(attacker) : -1;

    if (!igf.open || i < 0 || attacker == self || level.intermission_framenum)
        return;
    igf.cl[i].kills[IG_HeldWeapon(attacker)]++;
}

/* g_items.c, Touch_Item: an item taken */
/* every health box is the one item "Health": told apart by the box's own classname */
static const char *const ig_healthcls[4] = { "item_health_small", "item_health", "item_health_large", "item_health_mega" };

void IG_FightItem(edict_t *other, const edict_t *ent)
{
    const gitem_t *item = ent->item;
    int it = item ? ITEM_INDEX(item) : 0, team = other->client ? other->client->resp.ctf_team : 0, h;

    // B7 (2026-12-08): `ig_itemlog 1` logs each pickup with the item's spot, to tell two items of a kind apart
    // (q2ctf1's ledge rockets from the ones on the floor): igitem <client> <classname> <x y z> <team>
    if (gi.cvar("ig_itemlog", "0", 0)->integer && ent->classname && other->client && !level.intermission_framenum)
        gi.dprintf("igitem %d %.1f %s %.0f %.0f %.0f %d\n", (int)(other - g_edicts) - 1, level.time, ent->classname,
                   ent->s.origin[0], ent->s.origin[1], ent->s.origin[2], team);
    if (!igf.open || it <= 0 || it >= IG_FIGHT_ITEMS || level.intermission_framenum)
        return;
    team = team == CTF_TEAM1 || team == CTF_TEAM2 ? team : 0;
    for (h = 0; h < 4; h++)
        if (ent->classname && !strcmp(ent->classname, ig_healthcls[h])) {
            igf.health[h][team]++;
            return;
        }
    igf.items[it][team]++;
}

void IG_FightStatsReport(void)
{
    int i, w;

    if (!igf.open)
        return;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {
        edict_t *e = g_edicts + 1 + i;
        igf_cl_t *c = &igf.cl[i];

        if (!e->inuse || !e->client)
            continue;
        gi.dprintf("igfight client %d team %d spawns %d armed %d armedframes %d heavy %d heavyframes %d deaths %d "
                   "deathsunarmed %d fights %d fightsunarmed %d name %s\n", i, e->client->resp.ctf_team, c->spawns,
                   c->armed, c->armedframes, c->heavy, c->heavyframes, c->deaths, c->deathsunarmed, c->fights,
                   c->fightsunarmed, e->client->pers.netname);
        for (w = 0; w < IG_FIGHT_ITEMS && w < game.num_items; w++) {
            const gitem_t *it = GetItemByIndex(w);

            if (c->shots[w] || c->kills[w] || c->fightw[w])
                gi.dprintf("igfight weapon %d %s shots %d kills %d fights %d\n", i, w && it ? it->classname : "none",
                           c->shots[w], c->kills[w], c->fightw[w]);
        }
    }
    for (w = 1; w < IG_FIGHT_ITEMS && w < game.num_items; w++) {
        const gitem_t *it = GetItemByIndex(w);

        if (it && (igf.items[w][0] || igf.items[w][1] || igf.items[w][2]))
            gi.dprintf("igfight item %s team0 %d team1 %d team2 %d\n", it->classname, igf.items[w][0], igf.items[w][1], igf.items[w][2]);
    }
    for (w = 0; w < 4; w++)
        if (igf.health[w][0] || igf.health[w][1] || igf.health[w][2])
            gi.dprintf("igfight item %s team0 %d team1 %d team2 %d\n", ig_healthcls[w], igf.health[w][0], igf.health[w][1], igf.health[w][2]);
}
