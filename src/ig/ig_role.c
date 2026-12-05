/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_role.c -- a human's CTF role, chosen (IG-62; cvar ig_botrolemenu, off).
//
// The Q3 bots split each team's roles (defense, middle, offense) among
// themselves; a human's is read from where it plays (brain libvar
// ig_rolehuman), or chosen here: the CTF main menu's "My Role" row opens a page
// with Auto (read from play), Defense, Midfield and Offense, and the console
// command `role [auto|defense|midfield|offense]` does the same (bindable);
// `rolemenu` opens the page, `menu` the CTF main menu while on a team.
// The choices go to the brain as one libvar, `ig_rolepicks`: a digit per
// client slot, 0 auto, 1 defense, 2 middle, 3 offense; the bots fill the roles
// the humans leave.  A choice lasts until the player changes it or leaves.

#include "g_local.h"
#include "ig/ig.h"
#include "ctf/p_menu.h"
#include "bot/bl_main.h"

static int ig_rolepick[MAX_CLIENTS];
static int ig_roleread[MAX_CLIENTS];   // the bots' reading of the player (ig_rolesaw), 0 none yet
static const char *IG_RoleReadName(int c);
static void IG_RoleSayRead(edict_t *ent, int c);

static const char *const ig_rolenames[4] = { "Auto", "Defense", "Midfield", "Offense" };

bool IG_RoleMenuOn(void)
{
    return G_Ruleset() == RULESET_CTF && gi.cvar("ig_botrolemenu", "0", 0)->value != 0;
}

static int IG_RoleSlot(edict_t *ent)
{
    int c = ent ? (int)(ent - g_edicts) - 1 : -1;

    return c >= 0 && c < MAX_CLIENTS && c < game.maxclients ? c : -1;
}

// ClientDisconnect: the slot's next player starts on Auto
void IG_RolePickClear(edict_t *ent)
{
    int c = IG_RoleSlot(ent);

    if (c >= 0)
        ig_rolepick[c] = ig_roleread[c] = 0;
}

static void IG_RoleSet(edict_t *ent, int role)
{
    int c = IG_RoleSlot(ent);

    if (c < 0)
        return;
    ig_rolepick[c] = role;
    if (role)
        gi.cprintf(ent, PRINT_HIGH, "Your role: %s. The bots take the other roles.\n", ig_rolenames[role]);
    else
        IG_RoleSayRead(ent, c);
}

// IG_BotLibVars: the choices, as one digit per client slot
void IG_RolePicksLibVar(struct bot_library_s *lib)
{
    static char last[MAX_CLIENTS + 1] = "";
    char s[MAX_CLIENTS + 1];
    int i, n = game.maxclients < MAX_CLIENTS ? game.maxclients : MAX_CLIENTS;

    for (i = 0; i < n; i++)
        s[i] = IG_RoleMenuOn() ? '0' + ig_rolepick[i] : '0';
    s[n] = 0;
    if (!strcmp(s, last) && level.framenum % 10)
        return;
    lib->funcs.BotLibVarSet("ig_rolepicks", s);
    Q_strlcpy(last, s, sizeof(last));
}

// IG-64: the HUD's role line for this player -- 0 none, 1..3 chosen (Defense, Midfield, Offense),
// 4..6 Auto and the bots' reading, 7 Auto still watching
int IG_RoleHudLine(edict_t *ent)
{
    int c = IG_RoleSlot(ent);

    if (!IG_RoleMenuOn() || c < 0 || !ent->client || ent->client->resp.ctf_team < CTF_TEAM1)
        return 0;
    if (ig_rolepick[c])
        return ig_rolepick[c];
    return ig_roleread[c] >= 1 && ig_roleread[c] <= 3 ? 3 + ig_roleread[c] : 7;
}

// "Defense" / "not yet": the bots' reading
static const char *IG_RoleReadName(int c)
{
    return ig_roleread[c] >= 1 && ig_roleread[c] <= 3 ? ig_rolenames[ig_roleread[c]] : "watching";
}

// `role` on Auto: what the bots think
static void IG_RoleSayRead(edict_t *ent, int c)
{
    if (ig_roleread[c] >= 1 && ig_roleread[c] <= 3)
        gi.cprintf(ent, PRINT_HIGH, "Your role: Auto. The bots think you're playing %s.\n", ig_rolenames[ig_roleread[c]]);
    else
        gi.cprintf(ent, PRINT_HIGH, "Your role: Auto. The bots are still watching how you play (about 20 s).\n");
}

void CTFReturnToMain(edict_t *ent, ctf_pmenuhnd_t *p);
static void IG_RoleMenuShow(edict_t *ent);

static void IG_RolePickAuto(edict_t *ent, ctf_pmenuhnd_t *p) { IG_RoleSet(ent, 0); IG_RoleMenuShow(ent); }
static void IG_RolePickDef(edict_t *ent, ctf_pmenuhnd_t *p) { IG_RoleSet(ent, 1); IG_RoleMenuShow(ent); }
static void IG_RolePickMid(edict_t *ent, ctf_pmenuhnd_t *p) { IG_RoleSet(ent, 2); IG_RoleMenuShow(ent); }
static void IG_RolePickOff(edict_t *ent, ctf_pmenuhnd_t *p) { IG_RoleSet(ent, 3); IG_RoleMenuShow(ent); }

#define IG_ROLE_ROWS 12

static void IG_RoleMenuShow(edict_t *ent)
{
    static const ctf_SelectFunc_t pick[4] = { IG_RolePickAuto, IG_RolePickDef, IG_RolePickMid, IG_RolePickOff };
    static char text[IG_ROLE_ROWS][40];
    ctf_pmenu_t page[IG_ROLE_ROWS];
    int k, c = IG_RoleSlot(ent), cur;

    ctf_PMenu_Close(ent);
    if (c < 0)
        return;
    for (k = 0; k < IG_ROLE_ROWS; k++) {
        text[k][0] = 0;
        page[k].text = text[k];
        page[k].align = CTF_PMENU_ALIGN_LEFT;
        page[k].SelectFunc = NULL;
    }
    Q_snprintf(text[0], sizeof(text[0]), "*My Role");
    page[0].align = CTF_PMENU_ALIGN_CENTER;
    for (k = 0; k < 4; k++) {
        if (k == 0)
            Q_snprintf(text[2], sizeof(text[0]), "%s Auto (%s)", ig_rolepick[c] == 0 ? ">" : " ", IG_RoleReadName(c));
        else
            Q_snprintf(text[2 + k], sizeof(text[0]), "%s %s", ig_rolepick[c] == k ? ">" : " ", ig_rolenames[k]);
        page[2 + k].SelectFunc = pick[k];
    }
    Q_snprintf(text[8], sizeof(text[0]), "Console: role <name>");
    Q_snprintf(text[11], sizeof(text[0]), "TAB or ESC to close");
    Q_snprintf(text[10], sizeof(text[0]), "Return to Main Menu");
    page[10].SelectFunc = CTFReturnToMain;
    cur = 2 + ig_rolepick[c];
    ctf_PMenu_Open(ent, page, cur, IG_ROLE_ROWS, NULL);   // copies the rows
}

void IG_RoleMenu(edict_t *ent, ctf_pmenuhnd_t *p)
{
    IG_RoleMenuShow(ent);
}

// CTFUpdateJoinMenu: the "My Role" row (Threewave's empty row above Join Red),
// for a player on a team while the menu is on; empty otherwise, as upstream
void IG_RoleMenuRow(edict_t *ent, ctf_pmenu_t *row)
{
    static char text[40];
    int c = IG_RoleSlot(ent);

    row->text = NULL;
    row->SelectFunc = NULL;
    row->align = CTF_PMENU_ALIGN_LEFT;
    if (!IG_RoleMenuOn() || c < 0 || !ent->client || ent->client->resp.ctf_team < CTF_TEAM1)
        return;
    if (ig_rolepick[c])
        Q_snprintf(text, sizeof(text), "My Role: %s", ig_rolenames[ig_rolepick[c]]);
    else
        Q_snprintf(text, sizeof(text), "My Role: Auto (%s)", IG_RoleReadName(c));
    row->text = text;
    row->SelectFunc = IG_RoleMenu;
}

// `role [auto|defense|midfield|offense]`
bool IG_RoleCommand(edict_t *ent, const char *cmd)
{
    const char *a;
    int c = IG_RoleSlot(ent);

    // `ig_rolesaw <client> <role>`: a Q3 bot reporting its brain's reading of a
    // human (ignored from people); on Auto the player hears of a change
    if (!Q_stricmp(cmd, "ig_rolesaw")) {
        int h = -1, r = -1;

        // the brain's commands reach the game as the name and ONE argument
        // (be_interface_q2.c's adapter): "0 1" is argv(1) whole, so gi.args()
        if (sscanf(gi.args(), "%d %d", &h, &r) != 2)
            return true;

        if (!ent || !(ent->flags & (FL_BOTCLIENT | FL_BOT)) || h < 0 || h >= MAX_CLIENTS || h >= game.maxclients || r < 0 || r > 3)
            return true;
        if (r != ig_roleread[h] && r && !ig_rolepick[h] && IG_RoleMenuOn() && g_edicts[h + 1].inuse && g_edicts[h + 1].client)
            gi.cprintf(g_edicts + h + 1, PRINT_HIGH, "The bots think you're playing %s now.\n", ig_rolenames[r]);
        if (r != ig_roleread[h])
            gi.dprintf("igrolesaw %d %.1f %d\n", h, level.time, r);   // the reading, as the game got it
        ig_roleread[h] = r;
        return true;
    }
    // `rolemenu`: the My Role page; `menu`: the CTF main menu while on a team
    // (Threewave's `inven` opens it only before joining, then shows the
    // inventory, so the My Role row had no way in during play)
    if (IG_RoleMenuOn() && c >= 0 && ent->client && ent->client->resp.ctf_team >= CTF_TEAM1) {
        if (!Q_stricmp(cmd, "rolemenu")) {
            IG_RoleMenuShow(ent);
            return true;
        }
        if (!Q_stricmp(cmd, "menu")) {
            if (G_MenuActive(ent))
                G_MenuClose(ent);
            else
                CTFOpenJoinMenu(ent);
            return true;
        }
    }
    if (Q_stricmp(cmd, "role"))
        return false;
    if (!IG_RoleMenuOn() || c < 0) {
        gi.cprintf(ent, PRINT_HIGH, "Choosing a role is off.\n");
        return true;
    }
    a = gi.argv(1);
    if (!*a) {
        if (ig_rolepick[c])
            gi.cprintf(ent, PRINT_HIGH, "Your role: %s (chosen).\n", ig_rolenames[ig_rolepick[c]]);
        else
            IG_RoleSayRead(ent, c);
        gi.cprintf(ent, PRINT_HIGH, "Usage: role auto | defense | midfield | offense\n");
        return true;
    }
    if (!Q_stricmp(a, "auto") || !Q_stricmp(a, "a"))
        IG_RoleSet(ent, 0);
    else if (!Q_strncasecmp(a, "def", 3) || !Q_stricmp(a, "d"))
        IG_RoleSet(ent, 1);
    else if (!Q_strncasecmp(a, "mid", 3) || !Q_stricmp(a, "m"))
        IG_RoleSet(ent, 2);
    else if (!Q_strncasecmp(a, "off", 3) || !Q_strncasecmp(a, "att", 3) || !Q_stricmp(a, "o"))
        IG_RoleSet(ent, 3);
    else
        gi.cprintf(ent, PRINT_HIGH, "Usage: role auto | defense | midfield | offense\n");
    return true;
}
