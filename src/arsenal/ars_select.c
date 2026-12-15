/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_select.c -- proof of concept for choosing a gun (Billy, 2026-12-10): is it fast and easy?
// `arsenal 1` turns it on; 0 (default) is the fork unchanged.
//
// A number key is a gun type and holds a short list of guns.  The stock guns stand in for the real ones.
//   slotdown N   key N pressed: the gun last used on that key comes up at once, and the strip opens
//   weapnext / weapprev   while a key is held: move along that key's guns (the mouse wheel)
//   slotup N     key N released: the gun under the cursor is the choice
//   slot N       one press, no hold: the gun last used on that key
//   use <stock gun>   the default binds (1 = `use Blaster` ... 0 = `use BFG10K`) count as `slot N`
// With no key held the wheel moves along the guns of the key in hand, each step a switch.
// A gun that is not owned or has no ammo cannot be chosen: the cursor passes over it, the strip shows "--".
//
// Client side, per key (Quake 2 will not forward a +command, so an alias carries the press and the release):
//   alias +s2 "cmd slotdown 2"; alias -s2 "cmd slotup 2"; bind 2 +s2
//
// Switching is instant under `arsenal 1`: the lower and raise animations are skipped, and with
// `arsenal_cancel 1` (default) a change also cuts the firing animation of the gun in hand.
// `arsenal_live 1`: each wheel step while a key is held switches at once (default 0: on release).
// `arsenal_giveall 1`: a person spawns with every gun and ammo.
// The strip is a layout, sent each server frame while it shows; a scoreboard or menu takes the layout first.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define ARS_SLOTS   10
#define ARS_PER     6       // five guns a key is the plan's limit; key 2 has six until the fifth place is settled
#define ARS_LINGER  1.0f    // seconds the strip stays after the key is released

static const char *const ars_slotname[ARS_SLOTS] = {
    "HEAVY", "KIT", "SPREAD", "", "STREAM", "BEAM", "LOB", "ROCKET", "BOLT", "RAIL"
};
// stand-ins, by pickup name; the first is the key's plain gun
static const char *const ars_slotguns[ARS_SLOTS][ARS_PER] = {
    [1] = { "Blaster", "Ionripper", "Chainfist", "Phalanx" },  // blaster, saber, chainsaw, Riveter (the spike gun)
    [2] = { "Shotgun", "Super Shotgun", "ETF Rifle", "Disruptor", "Prox Launcher", "Chaingun" },   // Hydra, flamethrower, Skeet Sweeper, shock scatter; then Scrapper and Overburn (the Blunderbuss was tried here and dropped)
    [4] = { "Machinegun", "Nailgun", "Vampire Gun" },   // Thrasher; the others are items of their own (g_items.c)
    [5] = { "Plasma Beam" },
    [6] = { "Grenade Launcher", "Grenades", "Trap", "Tesla" },
    [7] = { "Rocket Launcher" },
    [8] = { "HyperBlaster" },
    [9] = { "Railgun" },
    [0] = { "BFG10K" },
};

static const gitem_t *ars_gun[ARS_SLOTS][ARS_PER];
static int ars_count[ARS_SLOTS];
static bool ars_built;

typedef struct {
    int     held;               // the key held down, -1 none
    int     cursor;             // position on the strip
    int     shown;              // the key the strip shows
    float   until;              // strip stays up to this level.time
    int     last[ARS_SLOTS];    // position last used on each key
    bool    used;               // has pressed +use at least once: knows the alt-fire bind
    int     told;               // spawns on which the alt-fire bind was explained
    bool    intro;              // has heard the mod's intro on this connection
    bool    ready;              // set up: a zeroed entry would read as "key 0 held" and pin the strip on it
} ars_client_t;

static ars_client_t ars_cl[MAX_CLIENTS];

// Testing aid: a person holds fire and the gun does nothing for a second and a half -> one log line with
// everything that could be holding the weapon back (Billy's "no gun fires until I die", 2026-12-10).
static struct { int frames, state, gunframe; } ars_stall[MAX_CLIENTS];

static void ARS_Dump(edict_t *ent, const char *why)
{
    gclient_t *cl = ent->client;

    gi.dprintf("arsstall %s %s: weapon %s new %s state %d gunframe %d grenade %d blew %d/%d ammo %d "
               "health %d dead %d model %d osp240 %d buttons %d latched %d\n", why, cl->pers.netname,
               cl->pers.weapon ? cl->pers.weapon->pickup_name : "none",
               cl->newweapon ? cl->newweapon->pickup_name : "none", cl->weaponstate, cl->ps.gunframe,
               cl->grenade_framenum ? (int)(cl->grenade_framenum - level.framenum) : 0, cl->grenade_blew_up,
               cl->trap_blew_up, cl->ammo_index ? cl->pers.inventory[cl->ammo_index] : -1, ent->health,
               ent->deadflag, ent->s.modelindex, G_IsOspRuleset() ? cl->resp.osp_r240 : -1, cl->buttons,
               cl->latched_buttons);
}

static void ARS_StallWatch(edict_t *ent)
{
    int c = ent - g_edicts - 1;
    gclient_t *cl = ent->client;

    if (!(cl->buttons & BUTTON_ATTACK) || ent->health < 1 || cl->weaponstate != ars_stall[c].state ||
        cl->ps.gunframe != ars_stall[c].gunframe) {
        ars_stall[c].frames = 0;
        ars_stall[c].state = cl->weaponstate;
        ars_stall[c].gunframe = cl->ps.gunframe;
        return;
    }
    if (++ars_stall[c].frames == 15)
        ARS_Dump(ent, "auto");
}

static bool ARS_On(void)
{
    static cvar_t *on;

    if (!on)
        on = gi.cvar("arsenal", "0", 0);
    return on->integer != 0;
}

bool ARS_Enabled(void)
{
    return ARS_On();
}

// Every gun of the mod can be turned off by a server: `arsenal_off "chainsaw flare"`.  A gun that is
// off loses its arsenal behaviour and cannot be chosen with the slot keys.
bool ARS_GunOn(const char *gun)
{
    static cvar_t *off;

    if (!ARS_On())
        return false;
    if (!off)
        off = gi.cvar("arsenal_off", "", 0);
    return !off->string[0] || !Q_stristr(off->string, gun);
}

// What the strip calls a gun: the mod's own name where a stock item only stands in for it.
static const char *ARS_ShownName(const gitem_t *it)
{
    static const char *const names[][2] = {
        { "Blaster", "Blaster" }, { "Ionripper", "Saber" }, { "Chainfist", "Chainsaw" }, { "Phalanx", "Riveter" },
        { "Shotgun", "Hydra" }, { "Super Shotgun", "Flamethrower" }, { "ETF Rifle", "Skeet Sweeper" }, { "Disruptor", "Shock Scatter" },
        { "Prox Launcher", "Scrapper" }, { "Chaingun", "Overburn" }, { "Machinegun", "Thrasher" },
    };
    size_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!Q_stricmp(it->pickup_name, names[i][0]))
            return names[i][1];
    return it->pickup_name;
}

// the mod's name for a stand-in, NULL = not one of the mod's guns yet
static const char *ARS_GunName(const gitem_t *it)
{
    if (!Q_stricmp(it->pickup_name, "Blaster"))
        return "blaster";
    if (!Q_stricmp(it->pickup_name, "Chainfist"))
        return "chainsaw";
    if (!Q_stricmp(it->pickup_name, "Ionripper"))
        return "saber";
    if (!Q_stricmp(it->pickup_name, "Phalanx"))
        return "riveter";
    if (!Q_stricmp(it->pickup_name, "Shotgun"))
        return "hydra";
    if (!Q_stricmp(it->pickup_name, "Super Shotgun"))
        return "flamethrower";
    if (!Q_stricmp(it->pickup_name, "ETF Rifle"))
        return "sweeper";
    if (!Q_stricmp(it->pickup_name, "Disruptor"))
        return "shock";
    if (!Q_stricmp(it->pickup_name, "Prox Launcher"))
        return "scrapper";
    if (!Q_stricmp(it->pickup_name, "Chaingun"))
        return "overburn";
    if (!Q_stricmp(it->pickup_name, "Machinegun"))
        return "thrasher";
    if (!Q_stricmp(it->pickup_name, "Nailgun"))
        return "nailgun";
    if (!Q_stricmp(it->pickup_name, "Vampire Gun"))
        return "vampire";
    return NULL;
}

// one gauge on screen: the gun in hand that has something to show
static int ARS_Gauge(edict_t *ent, const char **label)
{
    int g = ARS_BlasterGauge(ent, label);

    if (g < 0)
        g = ARS_SawGauge(ent, label);
    if (g < 0)
        g = ARS_SaberGauge(ent, label);
    if (g < 0)
        g = ARS_HydraGauge(ent, label);
    if (g < 0)
        g = ARS_SweeperGauge(ent, label);
    if (g < 0)
        g = ARS_ShockGauge(ent, label);
    if (g < 0)
        g = ARS_ScrapGauge(ent, label);
    if (g < 0)
        g = ARS_OverGauge(ent, label);
    if (g < 0)
        g = ARS_SpinGauge(ent, label);
    if (g < 0)
        g = ARS_NailGauge(ent, label);
    return g >= 0 ? g : ARS_VampGauge(ent, label);
}

static void ARS_Build(void)
{
    int s, i;
    const gitem_t *it;

    if (ars_built)
        return;
    ars_built = true;
    for (s = 0; s < ARS_SLOTS; s++) {
        ars_count[s] = 0;
        for (i = 0; i < ARS_PER && ars_slotguns[s][i]; i++)
            if ((it = FindItem(ars_slotguns[s][i])) != NULL && it->weaponthink)
                ars_gun[s][ars_count[s]++] = it;
    }
}

static ars_client_t *ARS_Client(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    if (!ent->client || c < 0 || c >= MAX_CLIENTS)
        return NULL;
    if (!ars_cl[c].ready) {     // first use since the library loaded
        memset(&ars_cl[c], 0, sizeof(ars_cl[c]));
        ars_cl[c].held = -1;
        ars_cl[c].ready = true;
    }
    return &ars_cl[c];
}

// owned, and enough ammo for a shot
static bool ARS_Usable(edict_t *ent, const gitem_t *it)
{
    const gitem_t *ammo;
    const char *name;

    if (!it || !ent->client->pers.inventory[ITEM_INDEX(it)])
        return false;
    if ((name = ARS_GunName(it)) != NULL && !ARS_GunOn(name))
        return false;   // turned off on this server
    if (name && !strcmp(name, "saber"))
        return true;    // the stand-in's cells are not the saber's: it needs no ammo
    if (name && !strcmp(name, "riveter"))
        return ARS_FlareAmmo(ent);  // shells, not the stand-in's slugs
    if (name && !strcmp(name, "flamethrower"))
        return ARS_FlamerAmmo(ent); // cells, not the stand-in's shells
    if (name && !strcmp(name, "sweeper"))
        return ARS_SweeperAmmo(ent);    // shells, not the stand-in's flechettes
    if (name && !strcmp(name, "shock"))
        return ARS_ShockAmmo(ent);      // cells, not the stand-in's rounds
    if (name && !strcmp(name, "scrapper"))
        return ARS_ScrapAmmo(ent);      // shells, not the stand-in's prox mines
    if (name && !strcmp(name, "overburn"))
        return ARS_OverAmmo(ent);      // shells, not the stand-in's bullets
    if (name && !strcmp(name, "nailgun"))
        return ARS_NailAmmo(ent);      // bullets, not the stand-in's cells
    if (!it->ammo)
        return true;
    if ((ammo = FindItem(it->ammo)) == NULL)
        return true;
    return ent->client->pers.inventory[ITEM_INDEX(ammo)] >= (it->quantity > 1 ? it->quantity : 1);
}

// the key and position of the gun in hand (or on its way up)
static bool ARS_Where(edict_t *ent, int *slot, int *pos)
{
    const gitem_t *it = ent->client->newweapon ? ent->client->newweapon : ent->client->pers.weapon;
    int s, i;

    for (s = 0; s < ARS_SLOTS; s++)
        for (i = 0; i < ars_count[s]; i++)
            if (ars_gun[s][i] == it) {
                *slot = s;
                *pos = i;
                return true;
            }
    return false;
}

// no lower, no raise; and the firing animation is cut short when asked
static void ARS_FastSwitch(edict_t *ent)
{
    gclient_t *cl = ent->client;
    int n;

    if (!cl->newweapon || ent->health < 1 || ent->deadflag || !cl->pers.weapon || cl->grenade_framenum)
        return;
    if (cl->weaponstate == WEAPON_FIRING && !gi.cvar("arsenal_cancel", "1", 0)->integer)
        return;     // Weapon_Generic changes when the shot's animation ends
    ChangeWeapon(ent);
    for (n = 0; n < 40 && cl->weaponstate == WEAPON_ACTIVATING && cl->pers.weapon; n++)
        Think_Weapon(ent);
}

static void ARS_Select(edict_t *ent, int slot, int pos)
{
    ars_client_t *a = ARS_Client(ent);
    const gitem_t *it = ars_gun[slot][pos];

    a->last[slot] = pos;
    if (it == ent->client->pers.weapon) {
        ent->client->newweapon = NULL;
        return;
    }
    ent->client->newweapon = it;
    ARS_FastSwitch(ent);
}

// the next gun on the key that can be chosen, from `pos` going `dir`; `pos` itself counts when `self`
static int ARS_Step(edict_t *ent, int slot, int pos, int dir, bool self)
{
    int i, p;

    for (i = self ? 0 : 1; i <= ars_count[slot]; i++) {
        p = ((pos + dir * i) % ars_count[slot] + ars_count[slot]) % ars_count[slot];
        if (ARS_Usable(ent, ars_gun[slot][p]))
            return p;
    }
    return -1;
}

static void ARS_Show(ars_client_t *a, int slot, float linger)
{
    a->shown = slot;
    a->until = level.time + linger;
}

// Quake 2's default binds are `use Blaster` on 1 ... `use BFG10K` on 0.  Under the mod each of those
// is a press of that number key, so nobody needs new binds or a changed autoexec.cfg.
static int ARS_StockKey(const char *name)
{
    static const char *const stock[ARS_SLOTS] = {
        "BFG10K", "Blaster", "Shotgun", "Super Shotgun", "Machinegun", "Chaingun", "Grenade Launcher",
        "Rocket Launcher", "HyperBlaster", "Railgun"
    };
    int s;

    for (s = 0; s < ARS_SLOTS; s++)
        if (!Q_stricmp(name, stock[s]))
            return s;
    return -1;
}

// OSP shows a connecting player its message of the day for ten seconds, as a scoreboard page that
// re-arms itself until its timer runs out (OSP_setStats).  It owns the layout, so the strip could not be
// drawn and a slot key or the wheel seemed dead for the first seconds after joining.  A weapon key
// during that page puts it away: the page is closed and its timer wound past the ten seconds.
static void ARS_DropMotd(edict_t *ent)
{
    gclient_t *cl = ent->client;

    if (G_IsOspRuleset()) {
        if (!cl->showscores || cl->resp.osp_r24c != 2)
            return;
        cl->resp.osp_r24c = 0;
        cl->showscores = false;
        cl->resp.osp_r0ac = level.framenum > 100 ? level.framenum - 100 : 0;
    }
}

bool ARS_Command(edict_t *ent, const char *cmd)
{
    ars_client_t *a;
    int slot, pos, dir, usekey = -1;
    bool down, up, tap;

    if (!ARS_On() || (a = ARS_Client(ent)) == NULL)
        return false;
    if (G_IsObserver(ent))
        return false;   // an observer has no guns: keys and wheel stay the chase camera's and the menus'
    ARS_Build();
    if (ARS_SaberCommand(ent, cmd))
        return true;
    if (!Q_stricmp(cmd, "arsdebug")) {
        ARS_Dump(ent, "asked");
        return true;
    }

    down = !Q_stricmp(cmd, "slotdown");
    up = !Q_stricmp(cmd, "slotup");
    if (!Q_stricmp(cmd, "use"))
        usekey = ARS_StockKey(gi.args());
    tap = !Q_stricmp(cmd, "slot") || usekey >= 0;
    if (down || up || tap) {
        ARS_DropMotd(ent);
        slot = usekey >= 0 ? usekey : atoi(gi.argv(1));
        if (slot < 0 || slot >= ARS_SLOTS || ent->health < 1 || ent->deadflag)
            return true;
        if (up) {
            if (a->held != slot)
                return true;
            a->held = -1;
            if (a->cursor >= 0 && ARS_Usable(ent, ars_gun[slot][a->cursor]))
                ARS_Select(ent, slot, a->cursor);
            ARS_Show(a, slot, ARS_LINGER);
            return true;
        }
        if (!ars_count[slot])
            return true;
        pos = ARS_Step(ent, slot, a->last[slot] < ars_count[slot] ? a->last[slot] : 0, 1, true);
        a->held = down ? slot : -1;
        a->cursor = pos;
        ARS_Show(a, slot, ARS_LINGER);
        if (pos < 0) {  // nothing on this key can be chosen
            gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
            return true;
        }
        ARS_Select(ent, slot, pos);
        return true;
    }

    dir = !Q_stricmp(cmd, "weapnext") ? 1 : !Q_stricmp(cmd, "weapprev") ? -1 : 0;
    if (!dir || ent->health < 1 || ent->deadflag)
        return false;
    ARS_DropMotd(ent);
    if (a->held >= 0) {     // a key is held: move the cursor along its guns
        slot = a->held;
        pos = ARS_Step(ent, slot, a->cursor < 0 ? 0 : a->cursor, dir, a->cursor < 0);
        if (pos >= 0) {
            a->cursor = pos;
            if (gi.cvar("arsenal_live", "0", 0)->integer)
                ARS_Select(ent, slot, pos);
        }
        ARS_Show(a, slot, ARS_LINGER);
        return true;
    }
    if (!ARS_Where(ent, &slot, &pos))
        return false;       // a gun that is on no key: the stock wheel
    pos = ARS_Step(ent, slot, pos, dir, false);
    if (pos >= 0) {
        a->cursor = pos;
        ARS_Select(ent, slot, pos);
    }
    ARS_Show(a, slot, ARS_LINGER);
    return true;
}

// Where things sit, in layout pixels from the bottom of the screen (yb, to the item's top).  The stock
// bar's weapon icon is at yb -50, 24 high; everything of ours stacks above it with a few pixels between,
// and OSP's player ID line, which sat at xv 44 yb -67 in the middle of that stack, goes beside the bar
// (ARS_HudIdX / ARS_HudIdY, a hook in sb_tourney_tail).  Planned with the layout tool, work/arsenal-hud.
#define ARS_Y_GBAR      -66     // the gauge picture, 12 high: 4 clear of the weapon icon
#define ARS_Y_GLABEL    -77     // its label
#define ARS_Y_NAME      -90     // the chosen gun's name
#define ARS_Y_ICONS     -118    // the strip's icons, 24 high
#define ARS_Y_HEAD      -132    // the strip's header
#define ARS_ID_X        337     // right of the stock bar's 320 columns, on the bottom row: his placing, for a wide screen
#define ARS_ID_Y        -12

int ARS_HudIdX(int x) { return gi.cvar("arsenal", "0", 0)->integer ? ARS_ID_X : x; }
int ARS_HudIdY(int y) { return gi.cvar("arsenal", "0", 0)->integer ? ARS_ID_Y : y; }

// The mod's intros, our own, in the client pack: one is played to a player who joins.  The first is
// arsenal/intro.wav, the next arsenal/intro2.wav, intro3.wav and so on with no gap in the numbers.
// The server counts the files in its own game folder at each join, so adding one needs no new
// build and no restart; which one plays is picked at random.
#define ARS_INTRO_MAX   9

static const char *ARS_IntroPick(void)
{
    static char name[40];
    char rel[64], path[MAX_OSPATH];
    FILE *f;
    int n, k;

    for (n = 1; n < ARS_INTRO_MAX; n++) {
        Q_snprintf(rel, sizeof(rel), "sound/arsenal/intro%d.wav", n + 1);
        if (!G_FsReadPath(path, sizeof(path), rel) || !(f = fopen(path, "rb")))
            break;
        fclose(f);
    }
    k = 1 + (int)(random() * n);
    if (k > n)
        k = n;
    if (k == 1)
        Q_snprintf(name, sizeof(name), "arsenal/intro.wav");
    else
        Q_snprintf(name, sizeof(name), "arsenal/intro%d.wav", k);
    return name;
}
#define ARS_TELL        3   // lives on which a player who has never pressed +use is told the bind
#define ARS_GAUGE_PICS  1   // 1: the gauge is a picture from the client pack; 0: a text bar, no pack needed
#define ARS_GAUGE_W     93  // the picture's width (mkgauge.py GAUGE_W)

// The strip: the key's guns in a row of icons, the cursor in brackets, its name under it.
void ARS_Hud(edict_t *ent)
{
    ars_client_t *a;
    char s[900];
    size_t len;
    int slot, i, x, n, cur, gauge;
    const gitem_t *it;
    const char *label = "";
    bool strip;

    if (!ARS_On() || (a = ARS_Client(ent)) == NULL || (ent->flags & (FL_BOT | FL_BOTCLIENT)) || G_IsObserver(ent))
        return;
    if ((ent->client->buttons | ent->client->latched_buttons) & BUTTON_USE)
        a->used = true;
    ARS_StallWatch(ent);
    ARS_SawFrame(ent);      // before the blaster, which uses up the +use press
    ARS_SaberFrame(ent);
    ARS_FlareFrame(ent);
    ARS_HydraFrame(ent);
    ARS_FlamerFrame(ent);
    ARS_SweeperFrame(ent);
    ARS_ShockFrame(ent);
    ARS_ScrapFrame(ent);
    ARS_OverFrame(ent);
    ARS_SpinFrame(ent);
    ARS_NailFrame(ent);
    ARS_VampFrame(ent);
    ARS_SlideFrame(ent);
    ARS_BlasterFrame(ent);
    if (a->held >= 0)
        a->until = level.time + ARS_LINGER;
    if (ent->health < 1)
        return;
    gauge = ARS_Gauge(ent, &label);
    ARS_Build();
    slot = a->shown;
    n = ars_count[slot];
    strip = level.time < a->until && n > 0;
    if (!strip && gauge < 0)
        return;     // nothing to show
    if (level.intermission_framenum || (ent->client->ps.stats[STAT_LAYOUTS] & LAYOUTS_LAYOUT))
        return;     // a scoreboard or menu has the layout
    if (a->held >= 0)
        cur = a->cursor;
    else if (!ARS_Where(ent, &i, &cur) || i != slot)
        cur = -1;

    s[0] = 0;
    // The gauge: one bar for every gun that needs one (charge, heat, battery ...).  As a picture it is
    // drawn by name from the client pack (tools/arsenal/mkgauge.py: 11 fill states per gun-type colour,
    // 'k' = kit, the only set so far), which uses none of the image slots; as text without the pack.
    if (gauge >= 0 && ARS_GAUGE_PICS)
        Q_snprintf(s, sizeof(s), "xv 0 yb %d cstring2 \"%s\" xv %d yb %d picn arsg_k%d ",
                   ARS_Y_GLABEL, label, 160 - ARS_GAUGE_W / 2, ARS_Y_GBAR, gauge > 10 ? 10 : gauge);
    else if (gauge >= 0)
        Q_snprintf(s, sizeof(s), "xv 0 yb -72 cstring2 \"%s\" xv 120 yb -62 string2 \"%.*s\" xv %d string \"%.*s\" ",
                   label, gauge, "==========", 120 + gauge * 8, 10 - gauge, "----------");
    if (!strip)
        n = 0;
    else {
        len = strlen(s);
        Q_snprintf(s + len, sizeof(s) - len, "xv 0 yb %d cstring2 \"%d %s\"", ARS_Y_HEAD, slot, ars_slotname[slot]);
    }
    for (i = 0; i < n; i++) {
        it = ars_gun[slot][i];
        x = 160 - n * 20 + i * 40 + 8;      // 40 wide cells, 24 wide icons
        len = strlen(s);
        if (ARS_Usable(ent, it) && it->icon)
            Q_snprintf(s + len, sizeof(s) - len, " xv %d yb %d picn %s", x, ARS_Y_ICONS, it->icon);
        else
            Q_snprintf(s + len, sizeof(s) - len, " xv %d yb %d string \"--\"", x + 4, ARS_Y_ICONS + 8);
        if (i == cur) {
            len = strlen(s);
            Q_snprintf(s + len, sizeof(s) - len, " xv %d yb %d string2 \"[\" xv %d string2 \"]\"", x - 9, ARS_Y_ICONS + 8, x + 25);
        }
    }
    if (strip && cur >= 0) {
        len = strlen(s);
        Q_snprintf(s + len, sizeof(s) - len, " xv 0 yb %d cstring \"%s\"", ARS_Y_NAME, ARS_ShownName(ars_gun[slot][cur]));
    }
    ent->client->ps.stats[STAT_LAYOUTS] |= LAYOUTS_LAYOUT;
    gi.WriteByte(svc_layout);
    gi.WriteString(s);
    gi.unicast(ent, false);
}

// A player who has just entered and is still an observer hears the intro better away from the fight:
// they start at the deathmatch spawn point farthest from everybody who is playing (game sounds fade
// with distance; the intro is played by their own client and does not).  They are free to fly off.
static void ARS_QuietSpot(edict_t *ent)
{
    edict_t *spot = NULL, *best = NULL, *e;
    float d, near, far = -1;
    int i;

    while ((spot = G_Find(spot, FOFS(classname), "info_player_deathmatch")) != NULL) {
        near = 99999;
        for (i = 1; i <= game.maxclients; i++) {
            e = g_edicts + i;
            if (!e->inuse || e == ent || !e->client || e->health <= 0 || G_IsObserver(e))
                continue;
            d = Distance(e->s.origin, spot->s.origin);
            if (d < near)
                near = d;
        }
        if (near > far) {
            far = near;
            best = spot;
        }
    }
    if (!best)
        return;
    VectorCopy(best->s.origin, ent->s.origin);
    ent->s.origin[2] += 9;
    VectorCopy(ent->s.origin, ent->s.old_origin);
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.origin[i] = COORD2SHORT(ent->s.origin[i]);
    VectorClear(ent->velocity);
    gi.linkentity(ent);
}

void ARS_Spawn(edict_t *ent)
{
    ars_client_t *a;
    int s, i;
    const gitem_t *it, *ammo;

    if (!ARS_On() || (ent->flags & (FL_BOT | FL_BOTCLIENT)))
        return;
    ARS_Build();
    ARS_SaberSpawn(ent);
    // The mod's intro, once for each connection (not again on a map change: this record is cleared
    // only when the player leaves) and to that player alone: their client is told to play it.
    if ((a = ARS_Client(ent)) != NULL && !a->intro) {
        a->intro = true;
        gi.WriteByte(svc_stufftext);
        gi.WriteString(va("play %s\n", ARS_IntroPick()));
        gi.unicast(ent, true);
        if (G_IsObserver(ent))
            ARS_QuietSpot(ent);
    }
    // Alt-fire is the +use button, which has no default key: say so on a new player's first lives, until
    // they have pressed it once.
    if ((a = ARS_Client(ent)) != NULL && !a->used && a->told < ARS_TELL) {
        a->told++;
        gi.cprintf(ent, PRINT_HIGH, "Arsenal: every gun has an alt-fire on the +use button. In the console: bind mouse2 +use\n");
        gi.centerprintf(ent, "Alt-fire needs a key.\nIn the console type:\nbind mouse2 +use");
    }
    if (gi.cvar("arsenal_giveall", "0", 0)->integer)
        for (s = 0; s < ARS_SLOTS; s++)
            for (i = 0; i < ars_count[s]; i++) {
                it = ars_gun[s][i];
                if (it->flags & IT_AMMO)    // a thrown weapon is its own ammo
                    ent->client->pers.inventory[ITEM_INDEX(it)] = 20;
                else
                    ent->client->pers.inventory[ITEM_INDEX(it)] = 1;
                if (it->ammo && (ammo = FindItem(it->ammo)) != NULL && ammo != it)
                    ent->client->pers.inventory[ITEM_INDEX(ammo)] = 100;
            }
    // A new life starts with the kit gun last used (key 1), not always the blaster.  The caller
    // brings pers.weapon up right after this.
    if ((a = ARS_Client(ent)) != NULL && a->last[1] < ars_count[1] && ARS_Usable(ent, ars_gun[1][a->last[1]]))
        ent->client->pers.weapon = ars_gun[1][a->last[1]];
}

void ARS_ClientClear(edict_t *ent)
{
    ars_client_t *a = ARS_Client(ent);

    if (a) {
        memset(a, 0, sizeof(*a));
        a->held = -1;
        a->ready = true;
    }
    ARS_BlasterClear(ent);
    ARS_SawClear(ent);
    ARS_SaberClear(ent);
    ARS_FlareClear(ent);
    ARS_HydraClear(ent);
    ARS_FlamerClear(ent);
    ARS_SweeperClear(ent);
    ARS_ShockClear(ent);
    ARS_ScrapClear(ent);
    ARS_OverClear(ent);
    ARS_SpinClear(ent);
    ARS_NailClear(ent);
    ARS_VampClear(ent);
    ARS_SlideClear(ent);
    ARS_StatusClear(ent);
}
