/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_hud.c -- IG-41 `ig_chasespeed 1`: a speedometer for chase cameras.
//
// A spectator chasing a player sees the player's horizontal speed, in small
// text under the "Chasing" line: `612 ups`.  A statusbar `num` would be the
// big HUD digits, so it rides on the chase layout instead, which UpdateChaseCam
// (g_chase.c) then sends every frame rather than every 32 -- about 60 bytes a
// frame to each spectator, and only while no scoreboard or menu has the layout.
// 0 (default): upstream, the layout every 32 frames and no speed.

#include "g_local.h"
#include "ig/ig.h"

bool IG_ChaseSpeedOn(void)
{
    static cvar_t *on;

    if (!on)
        on = gi.cvar("ig_chasespeed", "1", 0);
    return on->integer != 0;
}

// `ig_chasebrain 1` (Billy, 2026-11-30): under the speed, what a chased Quake III bot's brain is doing -- its
// task, route step, planner move and weapon -- the line the brain sends as the bot's own client command
// `ig_status "<line>"` when it changes (game_q3/ai_ig_status.c; pushed to the brain as the libvar of the same
// name). Humans' `ig_status` is ignored. 0 (default): nothing sent, nothing drawn.
static char ig_status[MAX_CLIENTS][128];

static bool IG_ChaseBrainOn(void)
{
    static cvar_t *on;

    if (!on)
        on = gi.cvar("ig_chasebrain", "0", 0);
    return on->integer != 0;
}

bool IG_BrainStatusCommand(edict_t *ent, const char *cmd)
{
    int i = ent - g_edicts - 1, j, k;
    const char *a;

    if (Q_stricmp(cmd, "ig_status"))
        return false;
    if (i < 0 || i >= MAX_CLIENTS || !(ent->flags & (FL_BOTCLIENT | FL_BOT)))
        return true;
    a = gi.args();
    for (j = k = 0; a[j] && k < (int) sizeof(ig_status[i]) - 1; j++)
        if (a[j] != '"' && a[j] != '\\')     // nothing that would end the layout's string
            ig_status[i][k++] = a[j];
    ig_status[i][k] = 0;
    if (gi.cvar("ig_chasebrain", "0", 0)->integer >= 2)    // 2: logged as well
        gi.dprintf("igbrain %d %.1f %s\n", i, level.time, ig_status[i]);   // client, seconds, line
    return true;
}

// The brain's line as a column to the right of the chase plate, one item a row (Billy, 2026-12-01):
//   get flag            <- the task (highlighted)
//   top-up: Rockets     <- what the bot does instead, or "on task"
//   hook  sling         <- the route step when it is not a plain walk, and the planner's move or "stock"
//   armed RL            <- armed or not, the weapon in hand
// The brain's line is "task > doing | step | move | weapon" (kept whole for the igbrain log).
static void IG_ChaseBrainColumn(const char *line, char *s, size_t size, bool osp)
{
    char buf[128], *part[4] = { 0 }, *task, *doing, *p, row[64];
    const char *rows[4];
    int n = 0, i, x = osp ? 312 : 208, y = osp ? -67 : -76;
    size_t len;

    Q_strlcpy(buf, line, sizeof(buf));
    for (p = buf; n < 4 && p; n++) {
        part[n] = p;
        if ((p = strstr(p, " | ")) != NULL) { *p = 0; p += 3; }
    }
    task = part[0];
    doing = (p = strstr(task, " > ")) ? (*p = 0, p + 3) : NULL;
    if (n < 4)    // "dead", or a line from an older brain: the whole of it, one row
        rows[0] = line, rows[1] = rows[2] = rows[3] = NULL;
    else {
        bool plain = !strcmp(part[1], "walk") || !strcmp(part[1], "-");    // a walk is most of the time: left out
        Q_snprintf(row, sizeof(row), "%s%s%s", plain ? "" : part[1], plain ? "" : "  ", part[2]);
        rows[0] = task; rows[1] = doing ? doing : "on task"; rows[2] = row; rows[3] = part[3];
    }
    for (i = 0; i < 4; i++) {
        if (!rows[i])
            continue;
        len = strlen(s);
        if (len >= size)
            return;
        Q_snprintf(s + len, size - len, " xv %d yb %d %s \"%s\"", x, y + 8 * i, i ? "string" : "string2", rows[i]);
    }
}

// Append the speed line to the chase layout `s`, placed under the chase text:
// OSP's plate sits at xv 44 yb -59, the others' at xv 0 yb -68.
void IG_ChaseSpeed(const edict_t *targ, char *s, size_t size, bool osp)
{
    float speed;
    size_t len;

    if (!IG_ChaseSpeedOn() || !targ)
        return;
    speed = sqrtf(targ->velocity[0] * targ->velocity[0] + targ->velocity[1] * targ->velocity[1]);
    len = strlen(s);
    if (len >= size)
        return;
    Q_snprintf(s + len, size - len, osp ? " xv 44 yb -51 string2 \"%d ups\"" : " xv 0 yb -60 string2 \"%d ups\"",
               (int)(speed + 0.5f));
    if (IG_ChaseBrainOn() && targ->client && targ - g_edicts - 1 >= 0 && targ - g_edicts - 1 < MAX_CLIENTS &&
        ig_status[targ - g_edicts - 1][0] && (targ->flags & (FL_BOTCLIENT | FL_BOT)))
        IG_ChaseBrainColumn(ig_status[targ - g_edicts - 1], s, size, osp);
}
