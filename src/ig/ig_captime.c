/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_captime.c -- IG-52 `ig_captimes 1`: CTF capture times and a
// fastest-capture table per map (Billy, 2026-11-29).
//
// - The capture message carries the carry's time: "Greed captured the BLUE flag!
//   (1m20.3s)" -- from the carrier's own pickup (Threewave's ctf_flagsince).
// - A run counts for the table when the carrier took the flag from its stand
//   (not a dropped flag picked up again). Players: the ten fastest per map;
//   bots: the one fastest, shown under them (the target the bots chase).
// - Saved at once on a new entry, to <homedir>/<gamedir>/captimes/<port>/<map>,
//   so a restart or a map changed by vote loses nothing. One line per entry:
//   "<tenths>\t<name>\t<date>\t<bot 0|1>".
// - Shown: a record line under the capture message; the top three and the best
//   bot at the level's end; `captimes` in the console, any time (Threewave's team
//   play has no OSP menu to put it in).
// 0 = upstream: the stock message, nothing kept.

#include "g_local.h"
#include "ig/ig.h"
#include "ctf/p_menu.h"
#include <time.h>

#define IG_CT_ROWS  10

typedef struct {
    int     tenths;     // 0 = empty
    char    name[32];
    char    date[16];
} igct_row_t;

static struct {
    char        map[MAX_QPATH];     // the table loaded for this map
    igct_row_t  rows[IG_CT_ROWS];   // players, fastest first
    igct_row_t  bot;                // the fastest bot
} igct;

static struct {
    float   since;      // level.time of the pickup
    bool    frombase;   // taken from the stand
} igct_carry[MAX_CLIENTS];

static bool IG_CapTimesOn(void)
{
    static cvar_t *on;

    if (!on)
        on = gi.cvar("ig_captimes", "0", 0);
    return on->integer && G_Ruleset() == RULESET_CTF;
}

static void IG_CapTimeText(int tenths, char *out, size_t size)
{
    if (tenths >= 600)
        Q_snprintf(out, size, "%dm%d.%ds", tenths / 600, (tenths % 600) / 10, tenths % 10);
    else
        Q_snprintf(out, size, "%d.%ds", tenths / 10, tenths % 10);
}

static bool IG_CapTimesPath(char *out, size_t size, bool write)
{
    char rel[MAX_OSPATH];

    if (Q_snprintf(rel, sizeof(rel), "captimes/%d/%s", (int)gi.cvar("port", "27910", 0)->value, level.mapname) >= sizeof(rel))
        return false;
    return write ? G_FsGamePath(out, size, rel) : G_FsReadPath(out, size, rel);
}

static void IG_CapTimesLoad(void)
{
    char file[MAX_OSPATH], line[256];
    FILE *f;
    int n = 0;

    if (!strcmp(igct.map, level.mapname))
        return;
    memset(&igct, 0, sizeof(igct));
    Q_strlcpy(igct.map, level.mapname, sizeof(igct.map));
    if (!IG_CapTimesPath(file, sizeof(file), false) || !(f = fopen(file, "r")))
        return;
    while (fgets(line, sizeof(line), f)) {
        igct_row_t r;
        int bot = 0;
        char *p = line, *name, *date;

        memset(&r, 0, sizeof(r));
        r.tenths = atoi(p);
        if (!(name = strchr(p, '\t')) || !(date = strchr(++name, '\t')))
            continue;
        *date++ = 0;
        if ((p = strchr(date, '\t'))) { *p++ = 0; bot = atoi(p); }
        date[strcspn(date, "\r\n")] = 0;
        Q_strlcpy(r.name, name, sizeof(r.name));
        Q_strlcpy(r.date, date, sizeof(r.date));
        if (r.tenths <= 0)
            continue;
        if (bot) igct.bot = r;
        else if (n < IG_CT_ROWS) igct.rows[n++] = r;
    }
    fclose(f);
}

static void IG_CapTimesSave(void)
{
    char file[MAX_OSPATH];
    FILE *f;
    int i;

    if (!IG_CapTimesPath(file, sizeof(file), true))
        return;
    G_FsCreatePath(file);
    if (!(f = fopen(file, "w"))) {
        gi.dprintf("ig: can't write %s\n", file);
        return;
    }
    for (i = 0; i < IG_CT_ROWS && igct.rows[i].tenths; i++)
        fprintf(f, "%d\t%s\t%s\t0\n", igct.rows[i].tenths, igct.rows[i].name, igct.rows[i].date);
    if (igct.bot.tenths)
        fprintf(f, "%d\t%s\t%s\t1\n", igct.bot.tenths, igct.bot.name, igct.bot.date);
    fclose(f);
}

/* g_ctf.c, at a flag pickup (from the stand, or dropped) */
void IG_CapTimeTake(edict_t *player, bool frombase)
{
    int i = player - g_edicts - 1;

    if (i < 0 || i >= MAX_CLIENTS)
        return;
    igct_carry[i].since = level.time;
    igct_carry[i].frombase = frombase;
}

/* ig_bot.c, when a drill moves its bot: a carry that was teleported is no run, so it is timed
 * but kept off the table (the next pickup from a stand counts again) */
void IG_CapTimeVoid(edict_t *player)
{
    int i = player - g_edicts - 1;

    if (i >= 0 && i < MAX_CLIENTS)
        igct_carry[i].frombase = false;
}

/* g_ctf.c, at a capture, in place of its message: the message, with the time when on */
void IG_CapTimeCapture(edict_t *player, const char *flagname)
{
    int i = player - g_edicts - 1, tenths, k;
    char t[32];
    igct_row_t row;
    bool bot = (player->flags & FL_BOT) != 0, record = false;

    if (!IG_CapTimesOn() || i < 0 || i >= MAX_CLIENTS) {
        gi.bprintf(PRINT_HIGH, "%s captured the %s flag!\n", player->client->pers.netname, flagname);
        return;
    }
    tenths = (int)((level.time - igct_carry[i].since) * 10 + 0.5f);
    if (tenths < 1)
        tenths = 1;
    IG_CapTimeText(tenths, t, sizeof(t));
    gi.bprintf(PRINT_HIGH, "%s captured the %s flag! (%s)\n", player->client->pers.netname, flagname, t);
    if (!igct_carry[i].frombase)
        return;     // a dropped flag picked up again: timed, not tabled

    IG_CapTimesLoad();
    memset(&row, 0, sizeof(row));
    row.tenths = tenths;
    Q_strlcpy(row.name, player->client->pers.netname, sizeof(row.name));
    {
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (tm) strftime(row.date, sizeof(row.date), "%Y-%m-%d", tm);
    }
    if (bot) {
        if (!igct.bot.tenths || tenths < igct.bot.tenths) {
            igct.bot = row;
            IG_CapTimesSave();
            gi.bprintf(PRINT_HIGH, "Fastest bot capture on %s: %s\n", level.mapname, t);
        }
        return;
    }
    for (k = 0; k < IG_CT_ROWS; k++)
        if (!igct.rows[k].tenths || tenths < igct.rows[k].tenths)
            break;
    if (k == IG_CT_ROWS)
        return;
    record = k == 0;
    memmove(&igct.rows[k + 1], &igct.rows[k], (IG_CT_ROWS - k - 1) * sizeof(igct_row_t));
    igct.rows[k] = row;
    IG_CapTimesSave();
    if (record)
        gi.bprintf(PRINT_HIGH, "New fastest capture on %s: %s %s\n", level.mapname, row.name, t);
    else
        gi.cprintf(player, PRINT_HIGH, "Your time is #%d on %s.\n", k + 1, level.mapname);
}

static void IG_CapTimesPrint(edict_t *to, int rows)
{
    char t[32];
    int k;

    IG_CapTimesLoad();
#define IGCT_OUT(...) do { if (to) gi.cprintf(to, PRINT_HIGH, __VA_ARGS__); else gi.bprintf(PRINT_HIGH, __VA_ARGS__); } while (0)
    if (!igct.rows[0].tenths && !igct.bot.tenths) {
        if (to) IGCT_OUT("No capture times on %s yet.\n", level.mapname);
        return;
    }
    IGCT_OUT("Fastest captures on %s:\n", level.mapname);
    for (k = 0; k < rows && k < IG_CT_ROWS && igct.rows[k].tenths; k++) {
        IG_CapTimeText(igct.rows[k].tenths, t, sizeof(t));
        IGCT_OUT("%2d. %-16s %8s  %s\n", k + 1, igct.rows[k].name, t, igct.rows[k].date);
    }
    if (igct.bot.tenths) {
        IG_CapTimeText(igct.bot.tenths, t, sizeof(t));
        IGCT_OUT("bot %-16s %8s  %s\n", igct.bot.name, t, igct.bot.date);
    }
#undef IGCT_OUT
}

/* g_cmds.c: `captimes` prints the map's table; true when the command was this one */
bool IG_CapTimesCommand(edict_t *ent, const char *cmd)
{
    if (Q_stricmp(cmd, "captimes"))
        return false;
    if (!IG_CapTimesOn()) {
        gi.cprintf(ent, PRINT_HIGH, "Capture times are off.\n");
        return true;
    }
    IG_CapTimesPrint(ent, IG_CT_ROWS);
    return true;
}

/* Threewave's observer menu (g_ctf.c joinmenu): the table as a menu page of its own, like Credits --
 * it stays until the player picks "Return to Main Menu" or closes the menu */
void CTFReturnToMain(edict_t *ent, ctf_pmenuhnd_t *p);

#define IG_CT_MENUROWS  17
void IG_CapTimesMenu(edict_t *ent, ctf_pmenuhnd_t *p)
{
    static char text[IG_CT_MENUROWS][40];
    ctf_pmenu_t page[IG_CT_MENUROWS];
    char t[32];
    int k;

    ctf_PMenu_Close(ent);
    if (!IG_CapTimesOn()) {
        gi.centerprintf(ent, "Capture times are off.");
        return;
    }
    IG_CapTimesLoad();
    for (k = 0; k < IG_CT_MENUROWS; k++) {
        text[k][0] = 0;
        page[k].text = text[k];
        page[k].align = CTF_PMENU_ALIGN_LEFT;
        page[k].SelectFunc = NULL;
    }
    Q_snprintf(text[0], sizeof(text[0]), "*Fastest Captures");
    Q_snprintf(text[1], sizeof(text[1]), "*%s", level.mapname);
    page[0].align = page[1].align = CTF_PMENU_ALIGN_CENTER;
    /* the panel is 24 characters wide: "10. " + 12 of the name + the time */
    for (k = 0; k < IG_CT_ROWS && igct.rows[k].tenths; k++) {
        IG_CapTimeText(igct.rows[k].tenths, t, sizeof(t));
        Q_snprintf(text[3 + k], sizeof(text[0]), "%2d. %-12.12s%8s", k + 1, igct.rows[k].name, t);
    }
    if (igct.bot.tenths) {
        IG_CapTimeText(igct.bot.tenths, t, sizeof(t));
        Q_snprintf(text[14], sizeof(text[0]), "bot %-12.12s%8s", igct.bot.name, t);
    }
    if (!igct.rows[0].tenths && !igct.bot.tenths)
        Q_snprintf(text[3], sizeof(text[0]), "No capture times yet.");
    Q_snprintf(text[16], sizeof(text[0]), "Return to Main Menu");
    page[16].SelectFunc = CTFReturnToMain;
    ctf_PMenu_Open(ent, page, -1, IG_CT_MENUROWS, NULL);   /* copies the rows */
}

/* p_hud.c, BeginIntermission: the top three and the best bot, to everyone */
void IG_CapTimesIntermission(void)
{
    if (IG_CapTimesOn())
        IG_CapTimesPrint(NULL, 3);
}
