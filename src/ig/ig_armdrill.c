/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_armdrill.c -- the re-arm drill (ig_armdrill 1; Billy, 2026-11-30: to watch a bot re-arm at
// its base -- rocket launcher, rockets, railgun, slugs -- over and over).
//
// For every bot: from its spawn, the time until it holds a rocket launcher with ig_armdrillrockets (15)
// rockets and a railgun with ig_armdrillslugs (20) slugs ("armed": the brain then sends it to its own flag,
// libvar ig_armdrill) and stands at its flag ("done"), or ig_armdrilltime (60) s. It is logged
// ("igarmdrill ... done|timeout after N s"), shown in the bot's name on the scoreboard's console line, and
// ig_armdrillpause (2) s later the bot is killed (the `kill` command, its 5 s guard kept, the weapon it holds
// switched to the blaster so its death drops nothing) to respawn at its
// base (in CTF, as a first spawn) and go again. Off: nothing here runs. A drill for watching; no effect on play once off.

#include "g_local.h"
#include "ig/ig.h"

void Cmd_Kill_f(edict_t *ent);   // g_cmds.c

static struct {
    int     spawnframe, doneframe, armedframe;
    vec3_t  spawn;
    bool    alive, logged;
} igad[MAX_CLIENTS];

static int IG_ArmDrillHas(const edict_t *e, const char *cls)
{
    const gitem_t *it = FindItemByClassname(cls);

    return it ? e->client->pers.inventory[ITEM_INDEX(it)] : 0;
}

/* at its own flag's stand: within 96 units of the team's flag item (CTF; elsewhere, armed is done) */
static bool IG_ArmDrillAtFlag(const edict_t *e)
{
    const char *cls;
    edict_t *f = NULL;

    if (G_Ruleset() != RULESET_CTF)
        return true;
    cls = e->client->resp.ctf_team == CTF_TEAM1 ? "item_flag_team1" : e->client->resp.ctf_team == CTF_TEAM2 ? "item_flag_team2" : NULL;
    if (!cls)
        return true;
    while ((f = G_Find(f, FOFS(classname), (char *) cls)) != NULL)
        if (!(f->spawnflags & DROPPED_ITEM) && Distance(f->s.origin, e->s.origin) < 96)
            return true;
    return false;
}

void IG_ArmDrillFrame(void)
{
    cvar_t *on = gi.cvar("ig_armdrill", "0", 0);
    int i;

    if (!on->value || level.intermission_framenum)
        return;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {
        edict_t *e = g_edicts + 1 + i;
        bool alive = e->inuse && e->client && (e->flags & (FL_BOTCLIENT | FL_BOT)) && e->health > 0 && !e->deadflag && !G_IsObserver(e);
        float secs;

        if (alive && !igad[i].alive) {          // a spawn
            igad[i].spawnframe = level.framenum;
            igad[i].doneframe = 0;
            igad[i].logged = false;
            igad[i].armedframe = 0;
            VectorCopy(e->s.origin, igad[i].spawn);
        }
        igad[i].alive = alive;
        if (!alive)
            continue;
        secs = (level.framenum - igad[i].spawnframe) / (float) BASE_FRAMERATE;
        if (!igad[i].logged) {
            bool armed = IG_ArmDrillHas(e, "weapon_rocketlauncher") && IG_ArmDrillHas(e, "weapon_railgun") &&
                         IG_ArmDrillHas(e, "ammo_rockets") >= gi.cvar("ig_armdrillrockets", "15", 0)->value &&
                         IG_ArmDrillHas(e, "ammo_slugs") >= gi.cvar("ig_armdrillslugs", "20", 0)->value;
            bool done = armed && IG_ArmDrillAtFlag(e);

            if (armed && !igad[i].armedframe) {
                igad[i].armedframe = level.framenum;
                gi.dprintf("igarmdrill %d armed after %.1f s at %.0f %.0f %.0f\n", i, secs, e->s.origin[0], e->s.origin[1], e->s.origin[2]);
            }

            if (done || secs > gi.cvar("ig_armdrilltime", "60", 0)->value) {
                gi.dprintf("igarmdrill %d %s after %.1f s armed %.1f rl %d rockets %d rail %d slugs %d at %.0f %.0f %.0f from %.0f %.0f %.0f name %s\n", i,
                           done ? "done" : "timeout", secs, igad[i].armedframe ? (igad[i].armedframe - igad[i].spawnframe) / (float) BASE_FRAMERATE : -1.0f, IG_ArmDrillHas(e, "weapon_rocketlauncher"), IG_ArmDrillHas(e, "ammo_rockets"),
                           IG_ArmDrillHas(e, "weapon_railgun"), IG_ArmDrillHas(e, "ammo_slugs"),
                           e->s.origin[0], e->s.origin[1], e->s.origin[2], igad[i].spawn[0], igad[i].spawn[1], igad[i].spawn[2], e->client->pers.netname);
                if (done)
                    gi.bprintf(PRINT_HIGH, "%s: re-armed in %.1f s, back at the flag in %.1f s\n", e->client->pers.netname,
                               (igad[i].armedframe - igad[i].spawnframe) / (float) BASE_FRAMERATE, secs);
                else
                    gi.bprintf(PRINT_HIGH, "%s: gave up after %.1f s (rl %d rockets %d rail %d slugs %d)\n", e->client->pers.netname, secs,
                               IG_ArmDrillHas(e, "weapon_rocketlauncher"), IG_ArmDrillHas(e, "ammo_rockets"),
                               IG_ArmDrillHas(e, "weapon_railgun"), IG_ArmDrillHas(e, "ammo_slugs"));
                igad[i].logged = true;
                igad[i].doneframe = level.framenum;
            }
            continue;
        }
        if (level.framenum - igad[i].doneframe >= gi.cvar("ig_armdrillpause", "2", 0)->value * BASE_FRAMERATE) {
            // back to the base: CTF puts only a first spawn there (resp.ctf_state 0, g_ctf.c), every later
            // one on the map's deathmatch spots -- the middle of q2ctf1 as often as not
            if (G_Ruleset() == RULESET_CTF)
                e->client->resp.ctf_state = 0;
            // nothing left behind: a death throws the weapon in hand (TossClientWeapon), and the next life
            // took that railgun at the lift's foot instead of going to the rail room (Billy, 2026-11-30)
            {
                const gitem_t *blaster = FindItem("Blaster");
                if (blaster)
                    e->client->pers.weapon = blaster;
            }
            Cmd_Kill_f(e);
        }
    }
}
