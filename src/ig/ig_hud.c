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

// ---- IG-64 `ig_hud 1` (Billy, 2026-12-05): the CTF HUD's role line and speed ----
//
// The role (IG-62's choice, or Auto and the bots' reading) in small text on the
// right edge under the two team score boxes ("Auto (Defense)" on Auto); the
// player's horizontal speed in small text just above the weapon icon, the
// crosshair id line moved up a line for it.  Both are `stat_string`s:
// the stat holds a configstring index, so the lines are configstrings written
// once a map -- the 7 role lines and the speeds 0..2000 in steps of 10 -- at the
// top of the general range (player names use its bottom; the OSP rulesets' own
// strings sit at general + 0..10 and never run under ctf).  Per frame only the
// two stats change.  Each player turns either off with `hudrole` / `hudspeed`
// (a toggle; or 0 / 1).  0 (default): the bar is upstream's, nothing is written.

#define IG_HUD_SPEEDS   201                 // 0, 10, .. 2000
#define IG_HUD_ROLES    8                   // [0] unused: IG_RoleHudLine's 1..7
#define IG_HUD_STRINGS  (IG_HUD_ROLES + IG_HUD_SPEEDS)

static bool ig_hudoff_role[MAX_CLIENTS], ig_hudoff_speed[MAX_CLIENTS], ig_hudoff_team[MAX_CLIENTS];
static bool ig_hudbar;                      // the bar this map carries the lines

// ---- IG-74 `ig_hudteam 1` (Billy, 2026-12-07): the team's roles, a row each ----
//
// To watch the bots take the roles a human on Auto leaves them: down the right
// edge, near the top, every player on the viewer's team in slot order
// -- name, then the role: a bot's as its brain holds it, with what it is doing
// for the team when that is something ("Offense, runner", "Midfield, cut off");
// a human's as the HUD's role line reads ("Auto (Defense)").  The bots send
// `ig_myrole <role> <tag>` on a change and every 5 s (ai_ig_roles.c).
// It is the player's layout while nothing else wants it -- no scoreboard or
// menu, alive, no intermission -- since a stat_string draws one line and CTF's
// free stats below 32 are spent (slots 32+ need the protocol extensions, off
// here): sent when it changes, when it takes the layout back, and every second
// (unreliable).  `hudteam` toggles it for the player.  Needs `ig_hud 1`;
// 0 (default): nothing sent or drawn.
static int ig_botrole[MAX_CLIENTS], ig_bottag[MAX_CLIENTS];
static char ig_teamrow[MAX_CLIENTS][48];
static int ig_teamframe = -1;
static bool ig_panelown[MAX_CLIENTS];
static unsigned ig_panelhash[MAX_CLIENTS];
static float ig_panelsent[MAX_CLIENTS];

static bool IG_HudOn(void)
{
    return G_Ruleset() == RULESET_CTF && gi.cvar("ig_hud", "0", 0)->integer != 0;
}

static int IG_HudBase(void)
{
    return game.csr.end - IG_HUD_STRINGS;   // the top of the general range
}

static const char *const ig_hudroles[8] = { "", "Defense", "Midfield", "Offense",
    "Auto (Defense)", "Auto (Midfield)", "Auto (Offense)", "Auto (watching)" };

// the rows' texts, once a frame
static void IG_HudTeamUpdate(void)
{
    // short (Billy, 2026-12-07: smaller, but whole words -- "Off" would puzzle a newcomer): 10-character names; a row
    // is at most 10 + 1 + 16 ("Midfield cut off") = 27 characters
    static const char *const tags[8] = { "", "runner", "carrier", "escort", "cut off", "return", "wait", "help D" };
    static const char *const shortrole[8] = { "-", "Defense", "Midfield", "Offense", "Auto (Defense)", "Auto (Midfield)", "Auto (Offense)", "Auto (watching)" };
    int i, line;
    edict_t *e;
    char *s;

    if (ig_teamframe == level.framenum)
        return;
    ig_teamframe = level.framenum;
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++) {
        e = g_edicts + 1 + i;
        s = ig_teamrow[i];
        s[0] = 0;
        if (!e->inuse || !e->client || e->client->resp.ctf_team < CTF_TEAM1)
            continue;
        if (e->flags & (FL_BOTCLIENT | FL_BOT)) {
            // the name without the bot tag (`botnametag`, "[BOT]"): the role says it is a bot, and the tag took
            // half of the 10 characters (Billy, 2026-12-07)
            const char *tag = gi.cvar("botnametag", "[BOT]", 0)->string, *nm = e->client->pers.netname;
            size_t tl = strlen(tag);
            if (tl && !strncmp(nm, tag, tl))
                for (nm += tl; *nm == ' '; nm++) ;
            int r = ig_botrole[i] >= 1 && ig_botrole[i] <= 3 ? ig_botrole[i] : 0, t = ig_bottag[i] >= 1 && ig_bottag[i] < 8 ? ig_bottag[i] : 0;
            Q_snprintf(s, sizeof(ig_teamrow[i]), "%-10.10s %s%s%s", nm, shortrole[r], t ? " " : "", t ? tags[t] : "");
        } else {
            line = IG_RoleHudLine(e);
            Q_snprintf(s, sizeof(ig_teamrow[i]), "%-10.10s %s", e->client->pers.netname, shortrole[line > 0 && line < 8 ? line : 0]);
        }
        for (; *s; s++)                     // nothing that would end the layout's string
            if (*s == '"' || *s == '\\')
                *s = '\'';
    }
}

// after G_SetStats' layout bit: the panel as the layout while nothing else has it
static void IG_HudTeamPanel(edict_t *ent, int c)
{
    char s[640];
    size_t len;
    unsigned h = 5381;
    int i, row = 0, team = ent->client->resp.ctf_team;
    bool own = gi.cvar("ig_hudteam", "0", 0)->integer != 0 && !ig_hudoff_team[c] && team >= CTF_TEAM1 &&
               ent->health > 0 && !level.intermission_framenum && !ent->client->chase_target &&
               !(ent->client->ps.stats[STAT_LAYOUTS] & LAYOUTS_LAYOUT);

    if (!own) {
        ig_panelown[c] = false;
        return;
    }
    IG_HudTeamUpdate();
    // on the right (Billy, 2026-12-07): rows are at most 27 characters, 216 pixels, ending 4 in
    Q_strlcpy(s, "xr -220 yt 48 string2 \"Roles\"", sizeof(s));
    for (i = 0; i < game.maxclients && i < MAX_CLIENTS && row < 10; i++)
        if (ig_teamrow[i][0] && g_edicts[1 + i].client->resp.ctf_team == team) {
            len = strlen(s);
            Q_snprintf(s + len, sizeof(s) - len, " yt %d string \"%s\"", 58 + 8 * row++, ig_teamrow[i]);
        }
    for (i = 0; s[i]; i++)
        h = h * 33 + (unsigned char) s[i];
    ent->client->ps.stats[STAT_LAYOUTS] |= LAYOUTS_LAYOUT;
    if (!ig_panelown[c] || h != ig_panelhash[c] || level.time - ig_panelsent[c] >= 1 || level.time < ig_panelsent[c]) {
        gi.WriteByte(svc_layout);
        gi.WriteString(s);
        gi.unicast(ent, !ig_panelown[c] || h != ig_panelhash[c]);   // reliable when it changed or came back
        ig_panelhash[c] = h;
        ig_panelsent[c] = level.time;
    }
    ig_panelown[c] = true;
}

// `ig_myrole <role> <tag>` from a Q3 bot (ignored from people): its role and what it does for the team
static bool IG_HudBotRole(edict_t *ent, const char *cmd)
{
    int i = (int)(ent - g_edicts) - 1, r = 0, t = 0;

    if (Q_stricmp(cmd, "ig_myrole"))
        return false;
    // (the brain's commands reach the game as the name and ONE argument: gi.args())
    if (i >= 0 && i < MAX_CLIENTS && (ent->flags & (FL_BOTCLIENT | FL_BOT)) && sscanf(gi.args(), "%d %d", &r, &t) == 2) {
        ig_botrole[i] = r;
        ig_bottag[i] = t;
    }
    return true;
}

void IG_HudBar(struct statusbar_s *sb)
{
    const char *const *roles = ig_hudroles;
    char s[32];
    int i;

    ig_hudbar = IG_HudOn() && IG_HudBase() >= game.csr.general + MAX_CLIENTS;
    if (!ig_hudbar)
        return;
    // right-aligned by padding: stat_string draws from x, so every line is 15
    // characters ending 2 pixels in from the right edge, as the score boxes do
    for (i = 1; i < IG_HUD_ROLES; i++) {
        Q_snprintf(s, sizeof(s), "%15s", roles[i]);
        gi.configstring(IG_HudBase() + i, s);
    }
    // centred over the weapon icon (xv 148..172, centre 160; drawn at yb -50, 24
    // high, so the line sits 2 pixels above its top: yb -60): stat_string draws
    // from x, so each speed is padded into 5 characters from xv 140 -- 3 digits
    // exactly centred, 2 and 4 half a character left
    for (i = 0; i < IG_HUD_SPEEDS; i++) {
        char d[8];
        int n = Q_snprintf(d, sizeof(d), "%d", i * 10);
        Q_snprintf(s, sizeof(s), "%*s%s", (5 - n) / 2, "", d);
        gi.configstring(IG_HudBase() + IG_HUD_ROLES + i, s);
    }

    sb_if(sb, SID_IG_ROLE);
    sb_layout(sb, "xr", -122);
    sb_layout(sb, "yb", -46);
    sb_stat_string(sb, SID_IG_ROLE);
    sb_endif(sb);

    sb_if(sb, SID_IG_SPEED);
    sb_layout(sb, "xv", 140);
    sb_layout(sb, "yb", -60);
    sb_stat_string(sb, SID_IG_SPEED);
    sb_endif(sb);

}

// the crosshair id line (the name of the player aimed at) is drawn at yb -58,
// where the speed now sits: with the lines on it goes up 12 pixels
int IG_HudIdViewY(int y)
{
    return IG_HudOn() ? y - 12 : y;
}

void IG_HudStats(edict_t *ent)
{
    int c = (int)(ent - g_edicts) - 1, line, v;

    G_SetStat(ent, SID_IG_ROLE, 0);
    G_SetStat(ent, SID_IG_SPEED, 0);
    if (!ig_hudbar || c < 0 || c >= MAX_CLIENTS || !ent->client || (ent->flags & (FL_BOTCLIENT | FL_BOT)))
        return;
    IG_HudTeamPanel(ent, c);
    if (ent->client->chase_target)          // a chase camera shows the chased player's own
        return;
    if (!ig_hudoff_role[c] && (line = IG_RoleHudLine(ent)) > 0)
        G_SetStat(ent, SID_IG_ROLE, game.csr.end - IG_HUD_STRINGS + line);   // (spelt out: tools/slotkind.py reads a configstring index by its game.csr)
    if (!ig_hudoff_speed[c] && ent->client->resp.ctf_team >= CTF_TEAM1 && ent->health > 0) {
        v = (int)(sqrtf(ent->velocity[0] * ent->velocity[0] + ent->velocity[1] * ent->velocity[1]) + 5) / 10;
        if (v >= IG_HUD_SPEEDS)
            v = IG_HUD_SPEEDS - 1;
        if (v > 0)                          // standing still: no line (Billy, 2026-12-05)
            G_SetStat(ent, SID_IG_SPEED, game.csr.end - IG_HUD_STRINGS + IG_HUD_ROLES + v);
    }
}

void IG_HudClear(edict_t *ent)
{
    int c = (int)(ent - g_edicts) - 1;

    if (c >= 0 && c < MAX_CLIENTS)
        ig_hudoff_role[c] = ig_hudoff_speed[c] = ig_hudoff_team[c] = false;
}

// `hudrole` / `hudspeed` [0|1]: no argument toggles
bool IG_HudCommand(edict_t *ent, const char *cmd)
{
    bool *off;
    const char *a, *what;
    int c = (int)(ent - g_edicts) - 1;

    if (IG_HudBotRole(ent, cmd))
        return true;
    if (!Q_stricmp(cmd, "hudteam"))
        off = ig_hudoff_team, what = "Team roles";
    else if (!Q_stricmp(cmd, "hudrole"))
        off = ig_hudoff_role, what = "Role";
    else if (!Q_stricmp(cmd, "hudspeed"))
        off = ig_hudoff_speed, what = "Speed";
    else
        return false;
    if (c < 0 || c >= MAX_CLIENTS)
        return true;
    if (!ig_hudbar) {
        gi.cprintf(ent, PRINT_HIGH, "The HUD's role and speed lines are off on this server.\n");
        return true;
    }
    a = gi.argv(1);
    off[c] = *a ? atoi(a) == 0 : !off[c];
    gi.cprintf(ent, PRINT_HIGH, "%s on the HUD: %s\n", what, off[c] ? "off" : "on");
    return true;
}
