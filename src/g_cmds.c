/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/
#include "g_local.h"
#include "bot/bl_cmd.h"
#include "bot/p_menulib.h"
#include "bot/p_observer.h"
#include "arena/arena.h"
#include "tourney/osp_hooks.h"
#include "m_player.h"
#include "ig/ig.h" // IG:
#include "arsenal/arsenal.h" // ARS:

static char *ClientTeam(edict_t *ent)
{
    char        *p;
    static char value[MAX_INFO_STRING];

    value[0] = 0;

    if (!ent->client)
        return value;

    Q_strlcpy(value, Info_ValueForKey(ent->client->pers.userinfo, "skin"), sizeof(value));
    p = strchr(value, '/');
    if (!p)
        return value;

    if ((int)(dmflags->value) & DF_MODELTEAMS) {
        *p = 0;
        return value;
    }

    // if ((int)(dmflags->value) & DF_SKINTEAMS)
    return ++p;
}

bool OnSameTeam(edict_t *ent1, edict_t *ent2)
{
    char    ent1Team[MAX_INFO_STRING];
    char    ent2Team[MAX_INFO_STRING];

    // Under arena a team is an RA2 TEAM, not a model or a skin.
    // RA2 replaces this function outright with `resp.teamnum == resp.teamnum`
    // and every arena rule that asks "are these two on a side together" -- the
    // friendly-fire pair in g_combat.c, score-by-damage, the crosshair ID --
    // asks it through here.  Left on baseq2's answer the question is decided by
    // `dmflags`, which under arena is not set, so every one of them answered
    // "no" and RA2's teams meant nothing to the damage rules.
    //
    // Two properties the donor's version leaves implicit and this one states:
    // a non-client is on nobody's team, and `teamnum` -1 is "not on a team"
    // (p_client.c: 0 is a real index), so two team-less clients are not
    // team-mates.  Neither is reachable from a live round -- you cannot fight
    // without a team -- and both are reachable from the lobby.
    if (G_Ruleset() == RULESET_ARENA) {
        if (!ent1->client || !ent2->client)
            return false;
        if (ent1->client->resp.teamnum < 0)
            return false;
        return ent1->client->resp.teamnum == ent2->client->resp.teamnum;
    }

    if (!((int)(dmflags->value) & (DF_MODELTEAMS | DF_SKINTEAMS)))
        return false;

    Q_strlcpy(ent1Team, ClientTeam(ent1), sizeof(ent1Team));
    Q_strlcpy(ent2Team, ClientTeam(ent2), sizeof(ent2Team));

    if (strcmp(ent1Team, ent2Team) == 0)
        return true;
    return false;
}

// Non-static: tourney's delegated dispatcher calls it.
void SelectNextItem(edict_t *ent, int itflags)
{
    gclient_t   *cl;
    int         i, index;
    const gitem_t   *it;

    cl = ent->client;

    // Menu input is consumed before anything else can interpret the
    // same key.  The menu owner decides which engine sees it.
    if (G_MenuActive(ent)) {
        if (cl->menu_owner == MENU_CTF)
            ctf_PMenu_Next(ent);
        else if (cl->menu_owner == MENU_ARENA)
            MenuNext(ent);
        else if (cl->menu_owner == MENU_TOURNEY)
            osp_PMenu_Next(ent);
        else if (cl->menu_owner == MENU_BOT)
            bot_MenuNext(ent);
        return;
    }

    if (cl->chase_target &&
        (!G_IsOspRuleset() || !cl->showscores)) {
        if (G_IsOspRuleset()) {
            if (cl->resp.osp_r010 > level.framenum)
                return;
            cl->resp.osp_r010 = level.framenum + 2;
        }
        ChaseNext(ent);
        return;
    }

    if (G_IsOspRuleset()) {
        if (OSP_IsMatch() && level.intermission_framenum)
            return;

        if (G_Ruleset() == RULESET_DM && cl->showscores &&
            cl->resp.osp_r24c != 1 &&
            cl->resp.osp_r010 <= level.framenum && active_clients) {
            cl->resp.osp_r010 = level.framenum + 2;
            cl->resp.osp_r2b0 = (cl->resp.osp_r2b0 + 1) % active_clients;
            DeathmatchScoreboard(ent);
        }
    }

    // scan  for the next valid one
    for (i = 1; i <= game.num_items; i++) {
        index = (cl->pers.selected_item + i) % game.num_items;
        if (!cl->pers.inventory[index])
            continue;
        it = &itemlist[index];
        if (!it->use)
            continue;
        if (!(it->flags & itflags))
            continue;

        cl->pers.selected_item = index;
        return;
    }

    cl->pers.selected_item = -1;
}

// Non-static: tourney's delegated dispatcher calls it.
void SelectPrevItem(edict_t *ent, int itflags)
{
    gclient_t   *cl;
    int         i, index;
    const gitem_t   *it;

    cl = ent->client;

    // Menu input is consumed before anything else can interpret the
    // same key.  The menu owner decides which engine sees it.
    if (G_MenuActive(ent)) {
        if (cl->menu_owner == MENU_CTF)
            ctf_PMenu_Prev(ent);
        else if (cl->menu_owner == MENU_ARENA)
            MenuPrev(ent);
        else if (cl->menu_owner == MENU_TOURNEY)
            osp_PMenu_Prev(ent);
        else if (cl->menu_owner == MENU_BOT)
            bot_MenuPrev(ent);
        return;
    }

    if (cl->chase_target) {
        if (G_IsOspRuleset()) {
            if (cl->resp.osp_r010 > level.framenum)
                return;
            cl->resp.osp_r010 = level.framenum + 2;
        }
        ChasePrev(ent);
        return;
    }

    if (G_IsOspRuleset()) {
        if (OSP_IsMatch() && level.intermission_framenum)
            return;

        if (G_Ruleset() == RULESET_DM && cl->showscores &&
            cl->resp.osp_r24c != 1 &&
            cl->resp.osp_r010 <= level.framenum && active_clients) {
            cl->resp.osp_r010 = level.framenum + 2;
            cl->resp.osp_r2b0 = (cl->resp.osp_r2b0 - 1) % active_clients;
            if (cl->resp.osp_r2b0 < 0)
                cl->resp.osp_r2b0 = active_clients - 1;
            DeathmatchScoreboard(ent);
        }
    }

    // scan  for the next valid one
    for (i = 1; i <= game.num_items; i++) {
        index = (cl->pers.selected_item + game.num_items - i) % game.num_items;
        if (!cl->pers.inventory[index])
            continue;
        it = &itemlist[index];
        if (!it->use)
            continue;
        if (!(it->flags & itflags))
            continue;

        cl->pers.selected_item = index;
        return;
    }

    cl->pers.selected_item = -1;
}

void ValidateSelectedItem(edict_t *ent)
{
    gclient_t   *cl;

    cl = ent->client;

    if (cl->pers.inventory[cl->pers.selected_item])
        return;     // valid

    SelectNextItem(ent, -1);
}

//=================================================================================

// The question every cheat command asks first, in baseq2's words: refused in
// deathmatch and co-op unless the server runs `cheats 1`.  baseq2 writes it out
// in each of its four; one copy is what lets Ground Zero's `disguise` ask the
// same question rather than a fifth spelling of it.
static bool CheatsRefused(edict_t *ent)
{
    if ((deathmatch->value || coop->value) && !sv_cheats->value) {
        gi.cprintf(ent, PRINT_HIGH, "You must run the server with '+set cheats 1' to enable this command.\n");
        return true;
    }
    return false;
}

/*
==================
Cmd_Give_f

Give items to a client
==================
*/
void Cmd_Give_f(edict_t *ent)
{
    char        *name;
    const gitem_t   *it;
    int         index;
    int         i;
    bool        give_all;
    edict_t     *it_ent;

    if (CheatsRefused(ent))
        return;

    name = gi.args();

    if (Q_stricmp(name, "all") == 0)
        give_all = true;
    else
        give_all = false;

    if (give_all || Q_stricmp(gi.argv(1), "health") == 0) {
        if (gi.argc() == 3)
            ent->health = Q_atoi(gi.argv(2));
        else
            ent->health = ent->max_health;
        if (!give_all)
            return;
    }

    if (give_all || Q_stricmp(name, "weapons") == 0) {
        for (i = 0; i < game.num_items; i++) {
            it = itemlist + i;
            if (!it->pickup)
                continue;
            if (!(it->flags & IT_WEAPON))
                continue;
            ent->client->pers.inventory[i] += 1;
        }
        if (!give_all)
            return;
    }

    if (give_all || Q_stricmp(name, "ammo") == 0) {
        for (i = 0; i < game.num_items; i++) {
            it = itemlist + i;
            if (!it->pickup)
                continue;
            if (!(it->flags & IT_AMMO))
                continue;
            Add_Ammo(ent, it, 1000);
        }
        if (!give_all)
            return;
    }

    if (give_all || Q_stricmp(name, "armor") == 0) {
        const gitem_armor_t *info;

        it = FindItem("Jacket Armor");
        ent->client->pers.inventory[ITEM_INDEX(it)] = 0;

        it = FindItem("Combat Armor");
        ent->client->pers.inventory[ITEM_INDEX(it)] = 0;

        it = FindItem("Body Armor");
        info = (const gitem_armor_t *)it->info;
        ent->client->pers.inventory[ITEM_INDEX(it)] = info->max_count;

        if (!give_all)
            return;
    }

    if (give_all || Q_stricmp(name, "Power Shield") == 0) {
        it = FindItem("Power Shield");
        it_ent = G_Spawn();
        it_ent->classname = it->classname;
        SpawnItem(it_ent, it);
        Touch_Item(it_ent, ent, NULL, NULL);
        if (it_ent->inuse)
            G_FreeEdict(it_ent);

        if (!give_all)
            return;
    }

    if (give_all) {
        for (i = 0; i < game.num_items; i++) {
            it = itemlist + i;
            if (!it->pickup)
                continue;
            if (it->flags & IT_NOT_GIVEABLE)                    // ROGUE
                continue;                                       // ROGUE
            if (it->flags & (IT_ARMOR | IT_WEAPON | IT_AMMO))
                continue;
            ent->client->pers.inventory[i] = 1;
        }
        return;
    }

    it = FindItem(name);
    if (!it) {
        name = gi.argv(1);
        it = FindItem(name);
        if (!it) {
            gi.cprintf(ent, PRINT_HIGH, "unknown item\n");
            return;
        }
    }

    if (!it->pickup) {
        gi.cprintf(ent, PRINT_HIGH, "non-pickup item\n");
        return;
    }

//ROGUE
    if (it->flags & IT_NOT_GIVEABLE) {
        gi.dprintf("item cannot be given\n");
        return;
    }
//ROGUE

    index = ITEM_INDEX(it);

    if (it->flags & IT_AMMO) {
        if (gi.argc() == 3)
            ent->client->pers.inventory[index] = Q_atoi(gi.argv(2));
        else
            ent->client->pers.inventory[index] += it->quantity;
    } else {
        it_ent = G_Spawn();
        it_ent->classname = it->classname;
        SpawnItem(it_ent, it);
        // PMM - since some items don't actually spawn when you say to ..
        if (!it_ent->inuse)
            return;
        // pmm
        Touch_Item(it_ent, ent, NULL, NULL);
        if (it_ent->inuse)
            G_FreeEdict(it_ent);
    }
}

/*
==================
Cmd_God_f

Sets client to godmode

argv(0) god
==================
*/
void Cmd_God_f(edict_t *ent)
{
    if (CheatsRefused(ent))
        return;

    ent->flags ^= FL_GODMODE;
    if (!(ent->flags & FL_GODMODE))
        gi.cprintf(ent, PRINT_HIGH, "godmode OFF\n");
    else
        gi.cprintf(ent, PRINT_HIGH, "godmode ON\n");
}

/*
==================
Cmd_Notarget_f

Sets client to notarget

argv(0) notarget
==================
*/
void Cmd_Notarget_f(edict_t *ent)
{
    if (CheatsRefused(ent))
        return;

    ent->flags ^= FL_NOTARGET;
    if (!(ent->flags & FL_NOTARGET))
        gi.cprintf(ent, PRINT_HIGH, "notarget OFF\n");
    else
        gi.cprintf(ent, PRINT_HIGH, "notarget ON\n");
}

/*
==================
Cmd_Noclip_f

argv(0) noclip
==================
*/
void Cmd_Noclip_f(edict_t *ent)
{
    if (CheatsRefused(ent))
        return;

    if (ent->movetype == MOVETYPE_NOCLIP) {
        ent->movetype = MOVETYPE_WALK;
        gi.cprintf(ent, PRINT_HIGH, "noclip OFF\n");
    } else {
        ent->movetype = MOVETYPE_NOCLIP;
        gi.cprintf(ent, PRINT_HIGH, "noclip ON\n");
    }
}

/*
==================
Cmd_Use_f

Use an inventory item
==================
*/

void Cmd_Use_f(edict_t *ent)
{
    int         index;
    const gitem_t   *it;
    char        *s;

    if (G_IsOspRuleset() &&
        ent->client->resp.osp_entered != ENTERED_ENTERED)
        return;

    s = gi.args();
    it = FindItem(s);
    if (!it) {
        gi.cprintf(ent, PRINT_HIGH, "unknown item: %s\n", s);
        return;
    }
    if (!it->use) {
        gi.cprintf(ent, PRINT_HIGH, "Item is not usable.\n");
        return;
    }

    index = ITEM_INDEX(it);
    if (!ent->client->pers.inventory[index]) {
        // RAFAEL
        if (strcmp(it->pickup_name, "HyperBlaster") == 0) {
            it = FindItem("Ionripper");
            index = ITEM_INDEX(it);
            if (!ent->client->pers.inventory[index]) {
                gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
                return;
            }
        }
        // RAFAEL
        else if (strcmp(it->pickup_name, "Railgun") == 0) {
            it = FindItem("Phalanx");
            index = ITEM_INDEX(it);
            if (!ent->client->pers.inventory[index]) {
                gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
                return;
            }
        } else {
            gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
            return;
        }
    }

    it->use(ent, it);
}

/*
==================
Cmd_Drop_f

Drop an inventory item
==================
*/
void Cmd_Drop_f(edict_t *ent)
{
    int         index;
    const gitem_t   *it;
    char        *s;

    if (G_IsOspRuleset()) {
        if (Q_stricmp(gi.args(), "tech") == 0 ||
            Q_stricmp(gi.args(), "rune") == 0) {
            it = OSP_What_Rune(ent);
            if (it)
                it->drop(ent, it);
            else
                gi.cprintf(ent, PRINT_HIGH, "No runes to drop.\n");
            return;
        }

        if (sync_stat < 4) {
            gi.cprintf(ent, PRINT_HIGH, "Cannot drop items during warmup!\n");
            return;
        }

        if (ent->client->resp.osp_entered != ENTERED_ENTERED ||
            ent->health <= 0)
            return;
    }

    // CTF: `drop tech` drops whichever tech you hold, since the four techs have
    // four classnames and the player has one key bound.
    if (Q_stricmp(gi.args(), "tech") == 0 && (it = CTFWhat_Tech(ent)) != NULL) {
        it->drop(ent, it);
        return;
    }

    s = gi.args();
    it = FindItem(s);
    if (!it) {
        gi.cprintf(ent, PRINT_HIGH, "unknown item: %s\n", s);
        return;
    }
    if (!it->drop || ((coop->value) && (it->flags & IT_STAY_COOP))) {
        gi.cprintf(ent, PRINT_HIGH, "Item is not dropable.\n");
        return;
    }

    index = ITEM_INDEX(it);
    if (!ent->client->pers.inventory[index]) {
        // RAFAEL
        if (strcmp(it->pickup_name, "HyperBlaster") == 0) {
            it = FindItem("Ionripper");
            index = ITEM_INDEX(it);
            if (!ent->client->pers.inventory[index]) {
                gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
                return;
            }
        }
        // RAFAEL
        else if (strcmp(it->pickup_name, "Railgun") == 0) {
            it = FindItem("Phalanx");
            index = ITEM_INDEX(it);
            if (!ent->client->pers.inventory[index]) {
                gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
                return;
            }
        } else {
            gi.cprintf(ent, PRINT_HIGH, "Out of item: %s\n", s);
            return;
        }
    }

    it->drop(ent, it);
}

/*
=================
Cmd_Inven_f
=================
*/
void Cmd_Inven_f(edict_t *ent)
{
    int         i;
    gclient_t   *cl;

    cl = ent->client;

    cl->showscores = false;
    if (G_Ruleset() == RULESET_ARENA)
        cl->scoremode = 0;
    cl->showhelp = false;

    // `inven` closes an open menu rather than opening the inventory behind it.
    if (G_MenuActive(ent)) {
        G_MenuClose(ent);
        cl->update_chase = true;
        return;
    }

    if (G_Ruleset() == RULESET_ARENA) {
        // The arena menu on connect and on `inven`.  G_MenuActive above
        // has already handled the close; this is the reopen.
        if (cl->curmenulink) {
            G_MenuOpen(ent, MENU_ARENA);
            DisplayMenu(ent);
        }
        return;
    }

    // This function is tourney's menu key.  The donor rewrites
    // Cmd_Inven_f into the opener for its own menus and never shows an
    // inventory at all, and osp_clientcmd.c still routes `menu`, `ctfmenu` and
    // `inven` here for that reason -- so with no arm the whole OSP menu tree
    // (team, vote, help, bots, HUD toggle) had no way in and only a referee,
    // who reaches OSP_adminMenu through `referee`, ever saw a menu.
    //
    // `osp_r010` is the mod's own two-frame debounce on menu keys, and
    // `osp_r02c` is "this client has opened a menu", which the 1-vs-1 queue
    // reads.  Both belong with the open, not with the caller.
    if (G_IsOspRuleset()) {
        if (cl->resp.osp_r010 <= level.framenum) {
            cl->resp.osp_r010 = level.framenum + 2;
            cl->resp.osp_r02c = 1;

            if (OSP_IsTeams())
                OSP_teamMenu(ent);
            else
                OSP_DMMenu(ent);
        }
        return;
    }

    if (cl->showinventory) {
        cl->showinventory = false;
        return;
    }

    // ...and under ctf, with no team yet, `inven` is how you reach the join
    // menu.  The arena menu wants the same, which is why the test is on the
    // ruleset here rather than inside CTFOpenJoinMenu.
    if (G_Ruleset() == RULESET_CTF && cl->resp.ctf_team == CTF_NOTEAM) {
        CTFOpenJoinMenu(ent);
        return;
    }

    cl->showinventory = true;

    gi.WriteByte(svc_inventory);
    for (i = 0; i < MAX_ITEMS; i++) {
        gi.WriteShort(cl->pers.inventory[i]);
    }
    gi.unicast(ent, true);
}

/*
=================
Cmd_InvUse_f
=================
*/
// Non-static: tourney's menus bind `invuse` and `invdrop`.  They are
// the same key to the menu and differ only in DIRECTION -- see OSP_menuSelect().
void Cmd_InvUse_f(edict_t *ent)
{
    const gitem_t   *it;

    if (G_MenuActive(ent)) {
        if (ent->client->menu_owner == MENU_CTF)
            ctf_PMenu_Select(ent);
        else if (ent->client->menu_owner == MENU_ARENA &&
                 !level.intermission_framenum)
            UseMenu(ent, 1);
        else if (ent->client->menu_owner == MENU_TOURNEY)
            OSP_menuSelect(ent, false);
        else if (ent->client->menu_owner == MENU_BOT)
            bot_MenuSelect(ent);
        return;
    }

    // This key is the player card, and the merge dropped the only site
    // that opens it.  `OSP_ScoreboardMessage` has a `case 8: OSP_showPlayer()`
    // arm -- one of its five pages -- and nothing in this tree ever wrote 8 to
    // `resp.osp_r24c`, so the page was unreachable: the donor's toggle lives
    // here rather than in `score`, because pressing USE on an open scoreboard is
    // how OSP asks for your own card.  Under RegularDM only (`dm`), which is the
    // donor's `!m_mode`; the other three have a match result on that key.
    // `osp_r2ac` is the card's own cursor and -1 is "closed".
    //
    // The two guards around it are the donor's as well: at intermission a match
    // ruleset consumes the key rather than using an item, and an OBSERVER uses
    // nothing at all -- the same `entered` gate as Cmd_Kill_f,
    // and an observer does carry a blaster for `it->use` to fire.
    if (G_IsOspRuleset()) {
        if (OSP_IsMatch() && level.intermission_framenum)
            return;

        if (G_Ruleset() == RULESET_DM && ent->client->showscores &&
            ent->client->resp.osp_r24c != 1 &&
            ent->client->resp.osp_r010 <= level.framenum && active_clients) {
            ent->client->resp.osp_r010 = level.framenum + 2;
            if (!ent->client->resp.osp_r24c) {
                ent->client->resp.osp_r24c = 8;
            } else {
                ent->client->resp.osp_r24c = 0;
                ent->client->resp.osp_r2ac = -1;
            }
            DeathmatchScoreboard(ent);
            return;
        }

        if (ent->client->resp.osp_entered != ENTERED_ENTERED)
            return;
    }

    ValidateSelectedItem(ent);

    if (ent->client->pers.selected_item == -1) {
        gi.cprintf(ent, PRINT_HIGH, "No item to use.\n");
        return;
    }

    it = &itemlist[ent->client->pers.selected_item];
    if (!it->use) {
        gi.cprintf(ent, PRINT_HIGH, "Item is not usable.\n");
        return;
    }
    it->use(ent, it);
}

/*
=================
Cmd_WeapPrev_f
=================
*/

void Cmd_WeapPrev_f(edict_t *ent)
{
    gclient_t   *cl;
    int         i, index;
    const gitem_t   *it;
    int         selected_weapon;

    cl = ent->client;

    if (!cl->pers.weapon)
        return;

    selected_weapon = ITEM_INDEX(cl->pers.weapon);

    // scan  for the next valid one
    for (i = 1; i <= game.num_items; i++) {
        // PMM - prevent scrolling through ALL weapons
//      index = (selected_weapon + i) % game.num_items;
        index = (selected_weapon + game.num_items - i) % game.num_items;
        if (!cl->pers.inventory[index])
            continue;
        it = &itemlist[index];
        if (!it->use)
            continue;
        if (!(it->flags & IT_WEAPON))
            continue;
        it->use(ent, it);
        // PMM - prevent scrolling through ALL weapons
//      if (cl->pers.weapon == it)
//          return; // successful
        if (cl->newweapon == it)
            return;
    }
}

/*
=================
Cmd_WeapNext_f
=================
*/
// Ground Zero's, like Cmd_WeapPrev_f above, so the pair is one algorithm run
// both ways: stop at the first weapon whose `use` takes (`newweapon == it`).
// The merge had kept Xatrix's copy of id's loop live and this one inside
// Xatrix's `#if 0`.  id's loop -- the spine's as well -- succeeds on
// `pers.weapon == it`, which only ChangeWeapon makes true, later, so only on
// wrapping round to the weapon in hand: every press `use`d every weapon
// owned, printed "No X for Y." for each one without ammo, and landed on the
// next weapon only because the last `use` before the wrap is the one that
// sticks.  Ground Zero reverses both scans for exactly that reason, so each
// command still goes where its name says.  Xatrix's shared slots are
// Use_Weapon2's and survive it: the Ionripper and the Phalanx are listed right
// after the HyperBlaster and the Railgun, so a `use` the slot hands to its
// partner fails this test and the scan takes the partner on its next step.
void Cmd_WeapNext_f(edict_t *ent)
{
    gclient_t   *cl;
    int         i, index;
    const gitem_t   *it;
    int         selected_weapon;

    cl = ent->client;

    if (!cl->pers.weapon)
        return;

    selected_weapon = ITEM_INDEX(cl->pers.weapon);

    // scan  for the next valid one
    for (i = 1; i <= game.num_items; i++) {
        // PMM - prevent scrolling through ALL weapons
//      index = (selected_weapon + game.num_items - i) % game.num_items;
        index = (selected_weapon + i) % game.num_items;
        if (!cl->pers.inventory[index])
            continue;
        it = &itemlist[index];
        if (!it->use)
            continue;
        if (!(it->flags & IT_WEAPON))
            continue;
        it->use(ent, it);
        // PMM - prevent scrolling through ALL weapons
//      if (cl->pers.weapon == it)
//          return; // successful
        if (cl->newweapon == it)
            return;
    }
}

/*
=================
Cmd_WeapLast_f
=================
*/
void Cmd_WeapLast_f(edict_t *ent)
{
    gclient_t   *cl;
    int         index;
    const gitem_t   *it;

    cl = ent->client;

    if (!cl->pers.weapon || !cl->pers.lastweapon)
        return;

    index = ITEM_INDEX(cl->pers.lastweapon);
    if (!cl->pers.inventory[index])
        return;
    it = &itemlist[index];
    if (!it->use)
        return;
    if (!(it->flags & IT_WEAPON))
        return;
    it->use(ent, it);
}

/*
=================
Cmd_InvDrop_f
=================
*/
void Cmd_InvDrop_f(edict_t *ent)
{
    const gitem_t   *it;

    if (G_Ruleset() == RULESET_ARENA) {
        // RA2 binds the menu's "back" to `drop`, the way it binds "select" to
        // `invuse`; there is nothing droppable in an arena anyway.
        if (G_MenuActive(ent) && ent->client->menu_owner == MENU_ARENA)
            UseMenu(ent, 0);
        // ...and with no menu open it drops nothing either, for the reason
        // ClientCommand gives for `drop`: a dropped weapon is an item in a
        // ruleset that has none, lying on the floor for whoever the round goes
        // to next.  RA2's own Cmd_InvDrop_f never drops anything.
        return;
    }

    // Tourney binds `invdrop` to the menu too, and it is the REVERSE
    // of `invuse`: OSP_menuSelect's flag is the step direction every settings
    // row reads (`osp_r290--` against `osp_r290++`) and the scan direction of
    // the player list.  Without this arm the flag was never once set, so nine
    // branches in osp_menus.c stood permanently on their false side and a
    // tourney menu value could be stepped up but never down.
    if (G_IsOspRuleset() && G_MenuActive(ent) &&
        ent->client->menu_owner == MENU_TOURNEY) {
        OSP_menuSelect(ent, true);
        return;
    }

    if (G_IsOspRuleset()) {
        if (sync_stat < 4) {
            gi.cprintf(ent, PRINT_HIGH, "Cannot drop items during warmup!\n");
            return;
        }

        if (ent->client->resp.osp_entered != ENTERED_ENTERED ||
            ent->health <= 0)
            return;
    }

    ValidateSelectedItem(ent);

    if (ent->client->pers.selected_item == -1) {
        gi.cprintf(ent, PRINT_HIGH, "No item to drop.\n");
        return;
    }

    it = &itemlist[ent->client->pers.selected_item];
    if (!it->drop || ((coop->value) && (it->flags & IT_STAY_COOP))) {
        gi.cprintf(ent, PRINT_HIGH, "Item is not dropable.\n");
        return;
    }
    it->drop(ent, it);
}

/*
=================
Cmd_Kill_f
=================
*/
// Non-static: tourney's match system kills a player on a team change.
void Cmd_Kill_f(edict_t *ent)
{
    // An observer has nothing to kill.  Threewave tests `solid != SOLID_NOT`,
    // which is its observer test: player_die leaves `solid` alone, so a dead
    // player passes it and may re-suicide, here as there.
    //
    // Tourney's spelling is its own and G_IsObserver() does not carry it: the
    // donor deleted baseq2's spectator system and says "watching" as
    // `resp.entered != ENTERED_ENTERED`, which is the second half of its
    // combined condition in this same function.  Asked here rather than added
    // to the shared predicate, because two of that predicate's other call sites
    // would then diverge from the donor.
    if (G_IsObserver(ent) ||
        (G_IsOspRuleset() && ent->client->resp.osp_entered != ENTERED_ENTERED))
        return;

    // Tourney exempts the countdown from the five-second guard: OSP_checkSync
    // kills everybody into a fresh spawn through this function at sync_stat 2,
    // and a player who respawned inside the last five seconds would otherwise
    // be left standing where they were while the rest of the map was reset.
    if ((level.framenum - ent->client->respawn_framenum) < 5 * BASE_FRAMERATE &&
        !(G_IsOspRuleset() && sync_stat == 2))
        return;

    // Dying ends `client_protect` spawn protection, so that it cannot
    // be carried through a suicide into the next life.
    if (G_IsOspRuleset())
        ent->client->resp.osp_r23c = 0;

    // The donor's three lines before the death.  The first two were what kept
    // a 1999 `kill` from leaving a glowing corpse: id's CopyToBodyQue copied
    // the whole entity state, `body->s = ent->s`, shell and rune glow
    // included.  q2pro's copies it field by field and takes neither -- here
    // and in the donor -- so they only clear a little early what
    // PutClientInServer clears again.  The third lets go of tourney's hook
    // ahead of the death; player_die lets go of it as well
    // (G_PlayerResetGrapple), so this is the donor's line kept in the donor's
    // place rather than the only release.
    if (G_IsOspRuleset()) {
        ent->s.effects = 0;
        ent->s.renderfx = 0;
        OSP_hookoff_cmd(ent);       // the donor's PlayerResetGrapple(ent)
    }

    ent->flags &= ~FL_GODMODE;
    ent->health = 0;
    meansOfDeath = MOD_SUICIDE;

//ROGUE
    // make sure no trackers are still hurting us.
    if (ent->client->tracker_pain_framenum)
        RemoveAttackingPainDaemons(ent);

    // Only a sphere that is still this player's (G_OwnedSphere): the pointer
    // can outlive its sphere, and freeing the slot it names freed whatever
    // had been spawned there since -- at every OSP match start, which kills
    // everybody through here.
    if (G_OwnedSphere(ent)) {
        G_FreeEdict(ent->client->owned_sphere);
        ent->client->owned_sphere = NULL;
    }
//ROGUE

    player_die(ent, ent, ent, 100000, ent->s.origin);

    // *** ...and the two after it, which the merge dropped. ***  The donor's
    // Cmd_Kill_f does not wait for the death frames: it stamps DEAD_DEAD and
    // respawns in the same call, so `kill` under tourney is "put me back at a
    // spawn point", not "lie here until I press fire".
    //
    // Which is load-bearing at the start of every match, and that is how the
    // gap was found -- played, not read.  OSP_checkSync ends the countdown by
    // killing EVERYBODY into a fresh spawn (sync_stat 2 -> 4) and then, in the
    // same frame, sweeping the map: gibs are freed and every `bodyque` is
    // unlinked, zeroed and hidden.  The sweep can only park the corpses that
    // Already EXIST when it runs, and a corpse exists because respawn() ->
    // CopyToBodyQue made one.  With the respawn missing, the kills made no
    // corpses for the sweep to find; each player then lay dead until they
    // pressed fire, and the body queued THEN -- after the sweep had run --
    // stayed lit in the middle of a live match, with whatever the death had
    // dropped beside it.  Measured on q2dm1: both players PM_DEAD with
    // STAT_HEALTH 0 at "Match has started!", and three entities in the world
    // that were not there at level load.
    //
    // Gated, because it is tourney's answer and not baseq2's: everywhere else
    // `kill` leaves a body that waits for the respawn button, which is the
    // behaviour ra2observer asserts a round outlives (g_cmds.c's `drop` note).
    if (G_IsOspRuleset()) {
        ent->deadflag = DEAD_DEAD;
        respawn(ent);
    }
}

/*
=================
Cmd_PutAway_f
=================
*/
void Cmd_PutAway_f(edict_t *ent)
{
    ent->client->showscores = false;
    // RA2's `putaway` clears `scoremode`; `showscores` is not the field its
    // HUD reads, so clearing only that left the arena board up.
    if (G_Ruleset() == RULESET_ARENA)
        ent->client->scoremode = 0;
    ent->client->showhelp = false;
    ent->client->showinventory = false;
    G_MenuClose(ent);
    if (G_IsOspRuleset())
        G_SetStat(ent, SID_OSP_LAYOUT1, 0);
    ent->client->update_chase = true;
}

static int PlayerSort(void const *a, void const *b)
{
    int     anum, bnum;

    anum = *(int *)a;
    bnum = *(int *)b;

    anum = game.clients[anum].ps.stats[STAT_FRAGS];
    bnum = game.clients[bnum].ps.stats[STAT_FRAGS];

    if (anum < bnum)
        return -1;
    if (anum > bnum)
        return 1;
    return 0;
}

/*
=================
Cmd_Players_f
=================
*/
// Non-static: tourney's delegated dispatcher calls it.
void Cmd_Players_f(edict_t *ent)
{
    int     i;
    int     count;
    char    small[64];
    char    large[1280];
    int     index[MAX_CLIENTS];

    // Tourney's own listing, because under tourney a player is
    // addressed by NUMBER -- `vote kick 3`, `accuracy 3`, `r_kick` -- and a
    // list of names sorted by frags does not say what those numbers are.  A
    // referee gets the address column as well, which is what `r_ban` needs;
    // `osp_e39c` is the referee flag.  Bots are marked so that a `removebots`
    // vote can be reasoned about.
    if (G_IsOspRuleset()) {
        edict_t *e;

        gi.cprintf(ent, PRINT_HIGH,
                   ent->osp_e39c ? "\nID:Name [Address]\n" : "\nID:Name\n");
        gi.cprintf(ent, PRINT_HIGH, "---------------------\n");

        for (i = 1; i <= game.maxclients; i++) {
            e = g_edicts + i;
            if (!e->inuse || !e->client)
                continue;

            if (e->flags & FL_BOT) {
                gi.cprintf(ent, PRINT_HIGH, "%2d:\"%s\" [BOT]\n",
                           e->client->resp.clientid, e->client->pers.netname);
            } else if (e->client->resp.clientid == -1) {
                gi.cprintf(ent, PRINT_HIGH, "XX:\"%s\" (Connecting)\n",
                           e->client->pers.netname);
            } else if (!ent->osp_e39c) {
                gi.cprintf(ent, PRINT_HIGH, "%2d:\"%s\"\n",
                           e->client->resp.clientid, e->client->pers.netname);
            } else {
                gi.cprintf(ent, PRINT_HIGH, "%2d:\"%s\" [%s]\n",
                           e->client->resp.clientid, e->client->pers.netname,
                           e->client->pers.address);
            }
        }
        return;
    }

    count = 0;
    for (i = 0; i < game.maxclients; i++)
        if (game.clients[i].pers.connected) {
            index[count] = i;
            count++;
        }

    // sort by frags
    qsort(index, count, sizeof(index[0]), PlayerSort);

    // print information
    large[0] = 0;

    for (i = 0; i < count; i++) {
        Q_snprintf(small, sizeof(small), "%3i %s\n",
                   game.clients[index[i]].ps.stats[STAT_FRAGS],
                   game.clients[index[i]].pers.netname);
        if (strlen(small) + strlen(large) > sizeof(large) - 100) {
            // can't print all of them in one packet
            Q_strlcat(large, "...\n", sizeof(large));
            break;
        }
        Q_strlcat(large, small, sizeof(large));
    }

    gi.cprintf(ent, PRINT_HIGH, "%s\n%i players\n", large, count);
}

/*
=================
Cmd_Wave_f
=================
*/
void Cmd_Wave_f(edict_t *ent)
{
    int     i;

    i = Q_atoi(gi.argv(1));

    // can't wave when ducked
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
        return;

    if (ent->client->anim_priority > ANIM_WAVE)
        return;

    ent->client->anim_priority = ANIM_WAVE;

    switch (i) {
    case 0:
        gi.cprintf(ent, PRINT_HIGH, "flipoff\n");
        ent->s.frame = FRAME_flip01 - 1;
        ent->client->anim_end = FRAME_flip12;
        break;
    case 1:
        gi.cprintf(ent, PRINT_HIGH, "salute\n");
        ent->s.frame = FRAME_salute01 - 1;
        ent->client->anim_end = FRAME_salute11;
        break;
    case 2:
        gi.cprintf(ent, PRINT_HIGH, "taunt\n");
        ent->s.frame = FRAME_taunt01 - 1;
        ent->client->anim_end = FRAME_taunt17;
        break;
    case 3:
        gi.cprintf(ent, PRINT_HIGH, "wave\n");
        ent->s.frame = FRAME_wave01 - 1;
        ent->client->anim_end = FRAME_wave11;
        break;
    case 4:
    default:
        gi.cprintf(ent, PRINT_HIGH, "point\n");
        ent->s.frame = FRAME_point01 - 1;
        ent->client->anim_end = FRAME_point12;
        break;
    }
}

// One flood check ships, and Q2PRO's is the one; Threewave renamed it
// CheckFlood and added a second call in Cmd_Say_f, which charges the counter
// twice for one message.  The name and the single call stay; g_ctf.c's
// CTFSay_Team calls this one, so linkage follows what calls what.
bool FloodProtect(edict_t *ent)
{
    int i, msgs = flood_msgs->value;
    gclient_t *cl = ent->client;

    if (msgs < 1)
        return false;

    if (level.time < cl->flood_locktill) {
        gi.cprintf(ent, PRINT_HIGH, "You can't talk for %d more seconds\n",
                   (int)(cl->flood_locktill - level.time));
        return true;
    }

    i = cl->flood_whenhead - min(msgs, FLOOD_MSGS) + 1;
    if (i < 0)
        i += FLOOD_MSGS;
    if (cl->flood_when[i] &&
        level.time - cl->flood_when[i] < flood_persecond->value) {
        cl->flood_locktill = level.time + flood_waitdelay->value;
        gi.cprintf(ent, PRINT_CHAT, "Flood protection:  You can't talk for %d seconds.\n",
                   (int)flood_waitdelay->value);
        return true;
    }

    cl->flood_whenhead = (cl->flood_whenhead + 1) % FLOOD_MSGS;
    cl->flood_when[cl->flood_whenhead] = level.time;
    return false;
}

static void OSP_Cmd_Say_f(edict_t *ent, bool team, bool arg0)
{
    int     i;
    int     quiet;
    char    text[2048];
    edict_t *other;

    if (G_IsOspRuleset()) {
        ent->client->resp.osp_r0d8 = 0;

        if (!team && !match_paused && FloodProtect(ent))
            return;

        if (team)
            Q_snprintf(text, sizeof(text), "(%s): ", ent->client->pers.netname);
        else
            Q_snprintf(text, sizeof(text), "%s: ", ent->client->pers.netname);

        if (arg0) {
            Q_strlcat(text, gi.argv(0), sizeof(text));
            Q_strlcat(text, " ", sizeof(text));
            Q_strlcat(text, gi.args(), sizeof(text));
        } else {
            Q_strlcat(text, COM_StripQuotes(gi.args()), sizeof(text));
        }

        // The donor logs the truncated line before appending its wire newline.
        text[150] = 0;
        OSP_Stats_Chat(text);
        Q_strlcat(text, "\n", sizeof(text));

        if (!team) {
            if (sync_stat > 2 && !match_paused) {
                if (dedicated->value)
                    gi.dprintf("%s", text);

                for (i = 1; i <= game.maxclients; i++) {
                    other = &g_edicts[i];
                    if (!other->inuse || !other->client)
                        continue;

                    quiet = other->client->resp.osp_r0b0;
                    if (other->client->resp.osp_entered != ENTERED_ENTERED ||
                        !quiet ||
                        (quiet == 1 &&
                         ent->client->resp.osp_entered == ENTERED_ENTERED) ||
                        other == ent)
                        gi.cprintf(other, PRINT_CHAT, "%s", text);
                }
            } else {
                gi.bprintf(PRINT_CHAT, "%s", text);
            }
            return;
        }

        if (dedicated->value)
            gi.dprintf("%s", text);

        for (i = 1; i <= game.maxclients; i++) {
            other = &g_edicts[i];
            if (!other->inuse || !other->client)
                continue;

            if (G_Ruleset() == RULESET_TDM) {
                if (ent->client->resp.team != other->client->resp.team)
                    continue;
            } else if ((ent->client->resp.osp_entered == ENTERED_ENTERED) !=
                       (other->client->resp.osp_entered == ENTERED_ENTERED)) {
                continue;
            }

            gi.cprintf(other, PRINT_CHAT, "%s", text);
        }
    }
}

/*
==================
Cmd_Say_f
==================
*/
// Non-static: tourney's delegated dispatcher calls it.
void Cmd_Say_f(edict_t *ent, bool team, bool arg0, bool bcast)
{
    int     j;
    edict_t *other;
    char    text[2048];

    if (gi.argc() < 2 && !arg0)
        return;

    if (G_IsOspRuleset()) {
        OSP_Cmd_Say_f(ent, team, arg0);
        return;
    }

    // FloodProtect alone, under arena too.  RA2's own spam counter -- six lines
    // in two seconds and the client was asked to `disconnect` itself, and
    // muted if it did not -- is the defect the pinned donor deleted
    // (rocketarena2@fa01a64: FloodProtect "is configurable, it expires, and
    // the server enforces it"), and section 7 rule 7 keeps a donor's fix.
    // `spamcount` and `spamtime` stay declared only because g_save.c's client
    // table names them.
    if (FloodProtect(ent))
        return;

    // RA2 deletes this test, and leaving it in leaked every team callout to
    // the other side.
    //
    // baseq2 has no teams of its own, so it decides whether `say_team` means
    // anything by asking dmflags for model- or skin-teams.  An arena team is
    // `resp.teamnum` and has nothing to do with either bit, nothing under arena
    // sets them, and no shipped config does -- so this line turned `say_team`
    // into a server-wide `say` on a mod that is played in teams and whose
    // audience is standing in the same room.
    if (G_Ruleset() != RULESET_ARENA &&
        !((int)(dmflags->value) & (DF_MODELTEAMS | DF_SKINTEAMS)))
        team = false;

    if (team)
        Q_snprintf(text, sizeof(text), "(%s): ", ent->client->pers.netname);
    else if (bcast)
        // RA2's `say_world`: reaches everyone even when teamplay would have
        // confined it, and marks itself so the other team knows why it heard.
        Q_snprintf(text, sizeof(text), "W:%s: ", ent->client->pers.netname);
    else
        Q_snprintf(text, sizeof(text), "%s: ", ent->client->pers.netname);

    if (arg0) {
        Q_strlcat(text, gi.argv(0), sizeof(text));
        Q_strlcat(text, " ", sizeof(text));
        Q_strlcat(text, gi.args(), sizeof(text));
    } else {
        Q_strlcat(text, COM_StripQuotes(gi.args()), sizeof(text));
    }

    // don't let text be too long for malicious reasons
    if (strlen(text) > 150)
        text[150] = 0;

    Q_strlcat(text, "\n", sizeof(text));

    if (dedicated->value)
        gi.cprintf(NULL, PRINT_CHAT, "%s", text);

    // The other half: RA2 keeps ordinary chat inside the arena it was said
    // in, and `say_world` -- the `bcast` arm, which marks itself "W:" so the
    // other arenas know why they heard it -- is the server-wide one.  The merge
    // delivered every `say` server-wide, which made `say_world` a synonym for
    // `say` and left `show_string`, the donor's own arena-scoped print, with no
    // chat caller at all.
    //
    // After the console line above and not before it: HiPrint() rewrites the
    // buffer in place, and the server log wants the plain text.
    if (G_Ruleset() == RULESET_ARENA && !team && !bcast) {
        show_string(PRINT_MEDIUM, HiPrint(text), ent->client->resp.context);
        return;
    }

    for (j = 1; j <= game.maxclients; j++) {
        other = &g_edicts[j];
        if (!other->inuse)
            continue;
        if (!other->client)
            continue;
        if (team) {
            // Observers are their own team for `say_team`.  An
            // observer's team chat reaches observers and nobody else, and a
            // player's reaches players -- otherwise the audience reads the
            // callouts, which is the whole reason the donor added this.
            bool i_watch = (ent->flags & FL_OBSERVER) != 0;
            bool they_watch = (other->flags & FL_OBSERVER) != 0;

            if (i_watch != they_watch)
                continue;
            if (!i_watch && !OnSameTeam(ent, other))
                continue;
            // RA2 adds a second condition of its own and it is the same
            // thought as the observer split above, one state finer: a team-mate
            // who is not in the same part of the round does not hear it.  Under
            // arena `fightstate` has three values -- spectating, alive, dead --
            // so a dead team-mate is neither an observer nor still in the
            // fight, and the callout is not theirs to read.
            if (G_Ruleset() == RULESET_ARENA &&
                other->client->resp.fightstate != ent->client->resp.fightstate)
                continue;
        }
        gi.cprintf(other, PRINT_CHAT, "%s", text);
    }
}

//======
//ROGUE
void Cmd_Ent_Count_f(edict_t *ent)
{
    int     x;
    edict_t *e;

    x = 0;

    for (e = g_edicts; e < &g_edicts[globals.num_edicts]; e++) {
        if (e->inuse)
            x++;
    }

    gi.dprintf("%d entites active\n", x);
}
//ROGUE
//======

void Cmd_PlayerList_f(edict_t *ent)
{
    int i;
    char st[80];
    char text[1400];
    edict_t *e2;

    // connect time, ping, score, name
    *text = 0;
    for (i = 0, e2 = g_edicts + 1; i < game.maxclients; i++, e2++) {
        if (!e2->inuse)
            continue;

        Q_snprintf(st, sizeof(st), "%02d:%02d %4d %3d %s%s\n",
                   (level.framenum - e2->client->resp.enterframe) / 600,
                   ((level.framenum - e2->client->resp.enterframe) % 600) / 10,
                   e2->client->ping,
                   e2->client->resp.score,
                   e2->client->pers.netname,
                   e2->client->pers.spectator ? " (spectator)" : "");
        if (strlen(text) + strlen(st) > sizeof(text) - 50) {
            if (strlen(text) < sizeof(text) - 12)
                Q_strlcat(text, "And more...\n", sizeof(text));
            gi.cprintf(ent, PRINT_HIGH, "%s", text);
            return;
        }
        Q_strlcat(text, st, sizeof(text));
    }
    gi.cprintf(ent, PRINT_HIGH, "%s", text);
}

/*
=================
ClientCommand
=================
*/
void ClientCommand(edict_t *ent)
{
    char    *cmd;

    if (!ent->client)
        return;     // not fully in game yet

    cmd = gi.argv(0);

    if (!level.intermission_framenum && ARS_Command(ent, cmd))  // ARS: slot keys and the wheel, ahead of tourney's own weapnext
        return;

    // OSP Tourney has 137 client commands.  Threewave's twelve are
    // arms in the chain below and that reads fine at twelve; 137 would triple
    // this file and put a donor's whole command surface in a spine file.  One
    // gate, one question: it returns true if it handled the command.
    if (G_IsOspRuleset() && OSP_ClientCommand(ent))
        return;

    if (Q_stricmp(cmd, "players") == 0) {
        Cmd_Players_f(ent);
        return;
    }
    if (Q_stricmp(cmd, "say") == 0) {
        // A speaker who is in no arena has nobody to be arena-local to,
        // so their `say` is the server-wide one; inside an arena it stays in it.
        // The donor's own condition, and it is why `say_world` exists.
        Cmd_Say_f(ent, false, false,
                  G_Ruleset() == RULESET_ARENA && !ent->client->resp.context);
        return;
    }
    if (Q_stricmp(cmd, "say_team") == 0 || Q_stricmp(cmd, "steam") == 0) {
        // CTF has its own team chat: it prefixes the team name, reports flag
        // and tech state through `%` macros, and reaches only the sender's
        // team rather than everyone with a matching skin.
        if (G_Ruleset() == RULESET_CTF)
            CTFSay_Team(ent, gi.args());
        else
            Cmd_Say_f(ent, true, false, false);
        return;
    }
    if (Q_stricmp(cmd, "score") == 0) {
        Cmd_Score_f(ent);
        return;
    }
    if (Q_stricmp(cmd, "help") == 0) {
        Cmd_Help_f(ent);
        return;
    }

    if (IG_BrainStatusCommand(ent, cmd))  // IG: ig_chasebrain, a bot brain's status line
        return;
    if (IG_RoleCommand(ent, cmd))   // IG: IG-62 `role`, a human's CTF role
        return;
    if (IG_ChaseModeCommand(ent, cmd))    // IG: IG-80 `chasemode`
        return;
    if (IG_HudCommand(ent, cmd))    // IG: IG-64 `hudrole`, `hudspeed`
        return;
    if (IG_CapTimesCommand(ent, cmd))  // IG: IG-52 `captimes`, the map's fastest captures
        return;
    if (IG_EndVoteCommand(ent, cmd))   // IG: IG-22 end-of-match vote keys
        return;
    if (level.intermission_framenum)
        return;

    // `drop` is a no-op under arena.  RA2 empties Cmd_Drop_f outright,
    // and the reason is already written down in this tree against
    // TossClientWeapon (p_client.c), which IS gated: an arena hands out a fixed
    // loadout and SpawnItem() frees every pickup on the map, so a dropped
    // weapon is an ITEM in a ruleset that has none, lying on the floor for
    // whoever the round goes to next.  The death route was closed and the one
    // the player drives was not.
    //
    // `kill` is the other half and is deliberately not taken.  RA2 dispatches
    // it to nothing, so this differs from the donor knowingly: Colosseum keeps
    // four rulesets and three campaigns that RA2 dropped, and `kill` is a
    // verb all of them have.  It is also load-bearing under arena rather than
    // merely tolerated: `ra2observer` asserts that a round OUTLIVES a fighter's
    // suicide and that wiping a side still ends it, which is a property of the
    // round machine worth testing and needs a way to reach it.  Whether an
    // arena fighter should be able to leave a round that way is a rules
    // question for the ruleset to answer, not a merge defect to correct.
    //
    // At the dispatcher rather than inside Cmd_Drop_f, because that function
    // has another caller that is not this one: CTF's `drop tech`.
    if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "drop") == 0)
        return;

    if (Q_stricmp(cmd, "use") == 0)
        Cmd_Use_f(ent);
    else if (Q_stricmp(cmd, "drop") == 0)
        Cmd_Drop_f(ent);
    else if (Q_stricmp(cmd, "give") == 0)
        Cmd_Give_f(ent);
    else if (Q_stricmp(cmd, "god") == 0)
        Cmd_God_f(ent);
    else if (Q_stricmp(cmd, "notarget") == 0)
        Cmd_Notarget_f(ent);
    else if (Q_stricmp(cmd, "noclip") == 0)
        Cmd_Noclip_f(ent);
    else if (Q_stricmp(cmd, "inven") == 0)
        Cmd_Inven_f(ent);
    else if (Q_stricmp(cmd, "invnext") == 0)
        SelectNextItem(ent, -1);
    else if (Q_stricmp(cmd, "invprev") == 0)
        SelectPrevItem(ent, -1);
    else if (Q_stricmp(cmd, "invnextw") == 0)
        SelectNextItem(ent, IT_WEAPON);
    else if (Q_stricmp(cmd, "invprevw") == 0)
        SelectPrevItem(ent, IT_WEAPON);
    else if (Q_stricmp(cmd, "invnextp") == 0)
        SelectNextItem(ent, IT_POWERUP);
    else if (Q_stricmp(cmd, "invprevp") == 0)
        SelectPrevItem(ent, IT_POWERUP);
    else if (Q_stricmp(cmd, "invuse") == 0)
        Cmd_InvUse_f(ent);
    else if (Q_stricmp(cmd, "invdrop") == 0)
        Cmd_InvDrop_f(ent);
    else if (Q_stricmp(cmd, "weapprev") == 0)
        Cmd_WeapPrev_f(ent);
    else if (Q_stricmp(cmd, "weapnext") == 0)
        Cmd_WeapNext_f(ent);
    else if (Q_stricmp(cmd, "weaplast") == 0)
        Cmd_WeapLast_f(ent);
    else if (Q_stricmp(cmd, "kill") == 0)
        Cmd_Kill_f(ent);
    else if (Q_stricmp(cmd, "putaway") == 0)
        Cmd_PutAway_f(ent);
    else if (Q_stricmp(cmd, "wave") == 0)
        Cmd_Wave_f(ent);
    // CTF's client commands.  Gated on the ruleset rather than registered
    // conditionally, so that a player who types `team` under dm gets the chat
    // fallback rather than silence.
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "team") == 0)
        CTFTeam_f(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "id") == 0)
        CTFID_f(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "yes") == 0)
        CTFVoteYes(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "no") == 0)
        CTFVoteNo(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "ready") == 0)
        CTFReady(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "notready") == 0)
        CTFNotReady(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "ghost") == 0)
        CTFGhost(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "admin") == 0)
        CTFAdmin(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "stats") == 0)
        CTFStats(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "warp") == 0)
        CTFWarp(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "boot") == 0)
        CTFBoot(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "observer") == 0)
        CTFObserver(ent);
    // The offhand hook.  Two commands rather than a +hook alias, which is
    // what 1999 did, and what every 1999 config binds.
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "hookon") == 0)
        CTFHook_f(ent);
    else if (G_Ruleset() == RULESET_CTF && Q_stricmp(cmd, "hookoff") == 0)
        CTFUnhook_f(ent);
    // The observer's eight, from the 1999 module: observer, autocam, chasecam,
    // cyclecam, setcam, camfixed, camname, observerhelp.  Asked as one
    // predicate, the shape the donor used, and only where the Gladiator
    // observer is the implementation in force -- under `arena` and `tourney`
    // the ruleset's own observer owns those verbs.
    else if (G_GladiatorObserver() && ClientObserverCmd(cmd, ent))
        ;
    // The lag simulation's two, from the 1999 module.  Client commands in the donor and
    // client commands here; `g_clientlag` decides whether they do anything, and
    // both say so when it is off rather than silently accepting a number.
    else if (Q_stricmp(cmd, "lag") == 0)
        Lag_SetClientLag(ent, Q_atoi(gi.argv(1)));
    else if (Q_stricmp(cmd, "lagvariance") == 0)
        Lag_SetClientLagVariance(ent, Q_atoi(gi.argv(1)));
    else if (Q_stricmp(cmd, "playerlist") == 0) {
        // Threewave deletes baseq2's Cmd_PlayerList_f and replaces it; the
        // union applies to functions as well as files, so both survive and the
        // ruleset picks.  CTF's adds team, ghost code and ready state; baseq2's
        // reports `resp.spectator`, which CTF has no equivalent for.
        if (G_Ruleset() == RULESET_CTF)
            CTFPlayerList(ent);
        else
            Cmd_PlayerList_f(ent);
    }
    // Rocket Arena's own commands.  `admin` and `playerlist` collide
    // with names that already mean something else here, so the ruleset picks
    // which meaning is live rather than either being renamed.
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "say_world") == 0)
        Cmd_Say_f(ent, false, false, true);
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "admin") == 0)
        Cmd_admin_f(ent);
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "arenaadmin") == 0)
        Cmd_arenaadmin_f(ent, 0);
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "menuhelp") == 0)
        Cmd_menuhelp_f(ent);
    // The offhand latch, and only the latch: whether it may fire is
    // RA_HookThink()'s question, asked every frame from ClientThink, because
    // `grapple` can be voted off and a round can end under a player who is
    // still holding the key.
    //
    // `hookon`/`hookoff` are the same latch under the names the rest of this
    // tree uses, and the names the brain sends: with `usehook` following
    // `grapple:` it plans grapple routes and issues EA_Command "hookon", which
    // only `ctf` answered -- so under arena every attempt fell through to the
    // chat line below, carrying whatever command line the engine had last
    // tokenized, and the bot never grappled.
    else if (G_Ruleset() == RULESET_ARENA &&
             (Q_stricmp(cmd, "grap_on") == 0 || Q_stricmp(cmd, "hookon") == 0))
        ent->client->ctf_hookstate = CTF_HOOK_STATE_ON;
    // TURNOFF rather than 0: it has to say "the offhand hook is finished" and
    // not merely "no offhand hook is out", because those are the two cases
    // RA_HookThink() has to tell apart -- a bare 0 is also what a player firing
    // the Grapple ITEM from the weapon slot looks like, and that hook is not
    // the latch's to release.
    else if (G_Ruleset() == RULESET_ARENA &&
             (Q_stricmp(cmd, "grap_off") == 0 || Q_stricmp(cmd, "hookoff") == 0))
        ent->client->ctf_hookstate = CTF_HOOK_STATE_TURNOFF;
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "listkeys") == 0)
        list_keys(ent);
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "listmaps") == 0)
        print_map_loop(ent);
    // get_next_map is NULL with no maploop, and a NULL `%s` is undefined.
    else if (G_Ruleset() == RULESET_ARENA && Q_stricmp(cmd, "nextmap") == 0) {
        const char *next = get_next_map(level.mapname);

        gi.cprintf(ent, PRINT_MEDIUM, "Next map is %s\n", next ? next : level.mapname);
    }
    // Three RA2 commands that are `return;` in the donor too -- clients bind
    // them and the server is expected to swallow them silently.
    else if (G_Ruleset() == RULESET_ARENA &&
             (Q_stricmp(cmd, "getdebugcode") == 0 ||
              Q_stricmp(cmd, "pcount") == 0 ||
              Q_stricmp(cmd, "play") == 0))
        return;
    else if (Q_stricmp(cmd, "entcount") == 0)       // PGM
        Cmd_Ent_Count_f(ent);                       // PGM
    // Ground Zero's own test command, and a cheat: Rogue monsters do not see a
    // disguised player, and RF_USE_DISGUISE has the client draw
    // players/<model>/disguise.pcx in place of the skin -- under ctf, tdm or
    // arena a player in no team's colours.  So it asks what god and notarget
    // ask.  trigger_disguise sets the flag itself and is not behind this.
    else if (Q_stricmp(cmd, "disguise") == 0) {     // PGM
        if (!CheatsRefused(ent))
            ent->flags |= FL_DISGUISED;
    }
    // From a client rather than the console, so `server` is false --
    // which is what makes the nine dump commands console-only.
    // `serveronlybotcmds` gates the rest and defaults to 1.  Asked LAST, and
    // before the chat fallback, so no bot name can shadow a ruleset's command.
    else if (BotCmd(cmd, ent, false))
        ;
    else  // anything that doesn't match a command will be a chat
        // Server-wide under arena, which is the donor's own asymmetry --
        // a mistyped command is not a callout and RA2 would rather everybody
        // saw it than that it vanished into one arena.
        Cmd_Say_f(ent, false, true, G_Ruleset() == RULESET_ARENA);
}
