/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// Bot setup and the botlib handshake, from osp-tourney@1895f8e.  The
// reconstruction's asm-matching address comments are stripped.
//===========================================================================
//
// Name:                bl_main.c
// Function:        bot setup
// Programmer:      Mr Elusive (MrElusive@demigod.demon.nl)
// Last update: 1999-02-10
// Tab Size:        3
//===========================================================================

#include <time.h>
#include "g_local.h"
#include "bot/bl_main.h"
#include "bot/bl_botlib.h"
#include "bot/bl_spawn.h"
#include "bot/bl_redirgi.h"
#include "bot/bl_botcfg.h"
#include "bot/bl_debug.h"
#include "bot/p_botmenu.h"
#include "ctf/g_ctf.h"
#include "tourney/osp_hooks.h"
#include "arena/arena.h"
#include "ig/ig.h" // IG:

#if defined(_WIN32)
#include <windows.h>
#define PATHSEPERATOR_CHAR          '\\'
#define PATHSEPERATOR_STR           "\\"
#else
#include <dlfcn.h>
#include <unistd.h>
#define PATHSEPERATOR_CHAR          '/'
#define PATHSEPERATOR_STR           "/"
#endif

bot_globals_t botglobals;

/*
===============================================================================

The seventeen tourney blocks, as runtime branches

The donor defines TOURNEY live in its g_local.h, so all seventeen apply
library-wide.  Here each one asks the active ruleset instead, and the tourney
state they read is reached through these accessors rather than through the
`extern int m_mode;` the donor put at the top of the file -- an extern that
resolves in every ruleset and answers with tourney's globals whether or not
tourney is running.  The mode accessor is gone with `m_mode` itself -- see
bl_main.h for the rule it protected, which the ruleset test now carries.

The donor also declared `extern void OSP_serverbotsRemove(void);` here and
never called it.  That is the familiar shape -- a donor's name declared outside
the header that owns it -- and it goes rather than being carried; the function
exists in src/tourney/ and osp_teams.c is what calls it.

===============================================================================
*/

int BotTourneyRunes(void)
{
    return G_IsOspRuleset() ? rune_stat : 0;
}

bool BotTourneyHook(void)
{
    return G_IsOspRuleset() && hook_enable &&
           (int)hook_enable->value != 0;
}

int BotTourneyVotedIn(void)
{
    return G_IsOspRuleset() ? bots_votedin : 0;
}

int BotTourneyVotedOut(void)
{
    return G_IsOspRuleset() ? bots_votedout : 0;
}

const char *BotMinPlayersCvar(void)
{
    // The cvar names stay PER RULESET.  tourney's readme, its configs
    // and its `bots_*` family all say bots_minplayers; every other ruleset's
    // 1999 documentation says minimumplayers.  Renaming either would break a
    // config file that has been correct for twenty years.
    return G_IsOspRuleset() ? "bots_minplayers" : "minimumplayers";
}

const char *BotFileCvar(void)
{
    return G_IsOspRuleset() ? "bots_botfile" : "botfile";
}

// One switch that replaces the flat count with a target read off the game
// itself.
//
// It was three cvars -- `ra_botfill`, `ctf_botfill`, `dm_botfill` -- named per
// ruleset, on the rule that a donor's own cvar names are kept so its
// twenty-year-old readme and configs keep working.  That rule does not apply:
// all three of these are Colosseum's own invention and appear in no donor's
// documentation at all.  What applies is one implementation per concept -- and
// one concept with three names was already only one implementation, since
// BotFillEnabled() and BotFillTarget() were shared from the first day.
//
// `sp` is the one ruleset where the switch does nothing, and it needs no arm:
// it has no bots, so G_BotsAllowed() has already refused before
// anything asks.
bool BotFillEnabled(void)
{
    return G_BotsAllowed() && gi.cvar("botfill", "0", 0)->value != 0;
}

cvar_t *BotMinPlayers(void)
{
    // "4" under tourney because osp_main.c's OSP_gameInit registers it with
    // that default and runs first; "0" everywhere else because that is what the
    // 1999 SDK's `minimumplayers` has always defaulted to and a server that
    // says nothing must not grow bots.
    return gi.cvar(BotMinPlayersCvar(),
                   G_IsOspRuleset() ? "4" : "0", 0);
}

cvar_t *BotFile(void)
{
    return gi.cvar(BotFileCvar(), "botcfg/bots.cfg", 0);
}

bool BotCountsAsPlayer(edict_t *cl_ent)
{
    if (!cl_ent->inuse || !cl_ent->client)
        return false;
    // The Gladiator SDK's own exclusion, and 1999 recorded it as a fix for
    // CTF and for RA2 alike: somebody watching is not somebody playing, so a
    // server full of spectators still fills up with bots.
    // G_IsObserver() is the one predicate that knows all four spellings of
    // that question.  Arena is asked first and differently, and here is why.
    // Under arena G_IsObserver() means `fightstate == FIGHT_SPECTATING`, which
    // is true of everyone not in the CURRENT ROUND -- the whole waiting queue
    // included.  Read through the generic test, a server with four bots of
    // whom two are fighting counts two players and adds two more, then four
    // more, for as long as anybody is waiting: `minimumplayers` would never be
    // satisfied.  What "playing" means under arena is being on a team, which
    // is also what that fix wants -- a person parked in arena 0 with
    // the team menu open is an audience and must not hold bots out.
    if (G_Ruleset() == RULESET_ARENA)
        return cl_ent->client->resp.teamnum >= 0;
    if ((cl_ent->flags & FL_OBSERVER) || G_IsObserver(cl_ent))
        return false;
    // Tourney adds a fourth state: connecting, entered, observing or queued.
    if (G_IsOspRuleset())
        return cl_ent->client->resp.osp_entered == ENTERED_ENTERED;
    return true;
}

//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void StringMakeGreen(char *str)
{
    cvar_t *v;
    //never make green on a dedicated server
    v = gi.cvar("dedicated", "0", 0);
    if (v->value) return;
    //set the last bit
    while(*str)
    {
        if (*str > ' ') *str |= 128;
        str++;
    } //end while
} //end of the function StringMakeGreen
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static int BotSwimming(vec3_t origin)
{
    vec3_t testorg;

    VectorCopy(origin, testorg);
    testorg[2] += 3;
    if (gi.pointcontents(testorg) & MASK_WATER) return true;
    return false;
} //end of the function BotSwimming
//===========================================================================
// hooked in G_RunFrame in g_main.c
// NOTE: don't call between: ClientBeginServerFrame and ClientEndServerFrames
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotExecuteInput(edict_t *bot)
{
    vec3_t angles, forward, right;
    usercmd_t ucmd;
    bot_input_t *bi;
    int client;
    bool holdfire;

    if (botglobals.nobotinput) return;

    client = DF_ENTCLIENT(bot);
    //
    if (!bot->client)
    {
        gi.dprintf("client %d without client structure\n", client);
        return;
    } //end if
    //get the input for this client
    if (botglobals.botnewinput[client])
    {
        botglobals.botnewinput[client] = false;
        bi = &botglobals.botinputs[client];
    } //end if
    else
    {
        //there's no new input
        return;
    } //end else
    //
    // usercmd_t
    //
    // byte msec;
    //      number of milliseconds since the last user command update of the client
    //
    // byte buttons;
    //      only BUTTON_ATTACK = 1, BUTTON_USE = 2 and BUTTON_ANY = 128 are
    //      sent from the client to the server.
    //
    // short angles[3];
    //      the current view angles of the client
    //
    // short forwardmove, sidemove, upmove;
    //      forwardmove and sidemove are relative to the given yaw
    //      upmove is not related to the given yaw
    //
    // A bot in an arena does not fire until the round starts.
    //
    // RA2 hands a fighter its ammo once per round and does not grant damage
    // until the countdown reaches zero (RA_RoundFighting), so a shot before
    // that is spent ammo and nothing else.  The brain cannot know this -- it
    // has no round, and no libvar tells it about one -- so the answer is the
    // BUTTON, which is the one thing this side of the seam owns: the brain goes
    // on aiming, tracking and choosing a weapon, and the usercmd_t carries no
    // attack out of the countdown.  Reported from a play test on `ra2map9`:
    // three bots shooting at a person for the whole of the round countdown,
    // when a shot cannot land and the ammo is the round's only load.
    //
    // The grapple needs no exemption: under arena it is never the weapon in
    // hand (Use_Weapon refuses it, as RA2's itemlist did), only the offhand
    // hook, which is a command and not ATTACK.
    holdfire = false;
    if (G_Ruleset() == RULESET_ARENA && !RA_RoundFighting(bot))
    {
        holdfire = true;

        if (bi->actionflags & ACTION_ATTACK)
        {
            botglobals.botstates[client].firecalls++;
            if (holdfire) botglobals.botstates[client].firedrops++;
        } //end if
    } //end if
    //clear the whole structure
    memset(&ucmd, 0, sizeof(usercmd_t));
    //the duration for the user command in milli seconds
    ucmd.msec = 1000 * bi->thinktime;
    //
    if (botglobals.nocldouble && (bi->actionflags & ACTION_DELAYEDJUMP))
    {
        bi->actionflags |= ACTION_JUMP;
        bi->actionflags &= ~ACTION_DELAYEDJUMP;
    } //end if
    //set the buttons
    // Both arms are gated, and the respawn one matters: it latches the button
    // DIRECTLY rather than through the command, and ClientLagThink runs
    // Think_Weapon on a latched attack whether the bot is dead or not.  Under
    // arena the latch is dead weight anyway -- ClientBeginServerFrame respawns
    // an arena client without asking for a button (p_client.c) -- so nothing is
    // lost by holding it back with the other.
    if ((bi->actionflags & ACTION_RESPAWN) && !holdfire)
    {
        bot->client->latched_buttons |= BUTTON_ATTACK;
    } //end if
    if ((bi->actionflags & ACTION_ATTACK) && !holdfire)
    {
        ucmd.buttons |= BUTTON_ATTACK;
    } //end if
    if (bi->actionflags & ACTION_USE)
    {
        ucmd.buttons |= BUTTON_USE;
    } //end if
    //set the view angles
    ucmd.angles[PITCH] = ANGLE2SHORT(bi->viewangles[PITCH]);
    ucmd.angles[YAW] = ANGLE2SHORT(bi->viewangles[YAW]);
    ucmd.angles[ROLL] = ANGLE2SHORT(bi->viewangles[ROLL]);
    //get the horizontal forward and right vector
    //if swimming movement is true 3d
    //get the pitch in the range [-180, 180]
    if (BotSwimming(bot->s.origin) || IG_BotSwimmingAtSurface(bot)) angles[PITCH] = bi->viewangles[PITCH];   // IG: ig_botnav, a bot afloat at the surface
    else angles[PITCH] = 0;
    angles[YAW] = bi->viewangles[YAW];
    angles[ROLL] = 0;
    AngleVectors(angles, forward, right, NULL);
    //set the view independent movement
    ucmd.forwardmove = DotProduct(forward, bi->dir) * bi->speed;
    ucmd.sidemove = DotProduct(right, bi->dir) * bi->speed;
    ucmd.upmove = fabsf(forward[2]) * bi->dir[2] * bi->speed;
    if (BotSwimming(bot->s.origin) || IG_BotSwimmingAtSurface(bot)) ucmd.upmove += IG_BotSwimUp(forward, bi->dir) * bi->speed;   // IG: ig_botswimfire, a swimmer aiming away from its way
    //normal keyboard movement
    if (bi->actionflags & ACTION_MOVEFORWARD) ucmd.forwardmove += 400;
    if (bi->actionflags & ACTION_MOVEBACK) ucmd.forwardmove -= 400;
    if (bi->actionflags & ACTION_MOVELEFT) ucmd.sidemove -= 400;
    if (bi->actionflags & ACTION_MOVERIGHT) ucmd.sidemove += 400;
    //jump/moveup
    if (bi->actionflags & ACTION_JUMP) ucmd.upmove += 400;
    //crouch/movedown
    if (bi->actionflags & ACTION_CROUCH) ucmd.upmove -= 400;
    //impulse always zero
    ucmd.impulse = 0;
    //light level at client location
    ucmd.lightlevel = 64;
    //
    // FL_BOTINPUT is set for the duration, so client code can tell a
    // synthesised command from a network one.
    bot->flags |= FL_BOTINPUT;
    //the Pmove function was probably designed to run at a higher frequency
    //than 10 Hz.  At this low frequency the movement code performs amazingly
    //bad: the step checking fails half the time, out of water jumping gets
    //pretty difficult, and gravity seems to fail when walking down stairs.
    //To get a higher frequency of Pmove calls the calls are doubled here by
    //calling ClientThink twice, with the ucmd milliseconds halved.  The AI
    //still runs at 10 Hz.
    if (!botglobals.nocldouble)
    {
        ucmd.msec /= 2;
        ClientThink(bot, &ucmd);
        if (bi->actionflags & ACTION_DELAYEDJUMP) ucmd.upmove += 400;
        ClientThink(bot, &ucmd);
    } //end if
    else
    {
        //call the client think function to execute the usercmd_t of the bot
        ClientThink(bot, &ucmd);
    } //end else
    //
    bot->flags &= ~FL_BOTINPUT;
    //set the ping of the bot
    bot->client->ping = 1000 * bi->thinktime + crand() * 20;
} //end of the function BotExecuteInput
//===========================================================================
// set the pmove_state_t of the bot
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotSetPMoveState(edict_t *bot)
{
    // The Gladiator SDK redefined PMF_DUCKED..PMF_NO_PREDICTION here as its own
    // documentation of what the engine passes in.  Q2PRO's shared.h defines the
    // same seven with identical values (BIT(0)..BIT(6)), so they are dropped
    // rather than shadowed; bit 7, which the SDK called PMF_UNUSED, is
    // PMF_TELEPORT_BIT to Q2PRO.
    //
    //the Quake2 engine does this for real clients
    VectorClear(bot->client->ps.pmove.delta_angles);
} //end of the function BotSetPMoveState
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static bot_library_t *GetBotLibrary(edict_t *bot)
{
    bot_library_t *lib;

    lib = botglobals.botstates[DF_ENTCLIENT(bot)].library;
    if (!lib)
    {
        gi.dprintf("bot (client %d) without bot library\n", DF_ENTCLIENT(bot));
    } //end if
    return lib;
} //end of the function GetBotLibrary
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
bool BotStarted(edict_t *bot)
{
    bot_library_t *lib;

    //if the bot already started
    if (botglobals.botstates[DF_ENTCLIENT(bot)].started) return true;
    //get the library the bot uses
    lib = GetBotLibrary(bot);
    if (!lib) return false;
    //if the library is initialized
    if (lib->funcs.BotLibraryInitialized())
    {
        //NOTE: set the inuse flag to false because the bot isn't loaded
        //          from a savegame
        bot->inuse = false;
        //the Quake2 server calls this function for real clients
        ClientBegin(bot);
        //ClientBegin can destroy the bot it is beginning: under the OSP team
        //rulesets a bot that finds both teams full or locked is removed by
        //OSP_addTeamMember, and BotDestroy clears the edict and the bot state.
        //Flagging that edict now would leave a free slot marked FL_BOT and
        //`started` for whoever the engine seats there next.
        if (!bot->inuse || !botglobals.botstates[DF_ENTCLIENT(bot)].active)
            return false;
        //
        bot->flags |= FL_BOT;
        //the bot has started
        botglobals.botstates[DF_ENTCLIENT(bot)].started = true;
        return true;
    } //end if
    return false;
} //end of the function BotStarted

//==========================================================================
//
// usage of imported functions from library
//
//==========================================================================

//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotLoadMap(char *mapname)
{
    bot_library_t *lib, *nextlib;
    int err;

    for (lib = botglobals.firstbotlib; lib; lib = nextlib)
    {
        nextlib = lib->next;
        err = lib->funcs.BotLoadMap(mapname,
                                    bot_max_modelindexes, modelindexes,
                                    bot_max_soundindexes, soundindexes,
                                    bot_max_imageindexes, imageindexes);
        if (err != BLERR_NOERROR)
        {
            int i;
            edict_t *cl_ent;

            //a map that would not load stops the fill asking THIS botlib for the
            //level -- the next one `botlibs` names is asked instead
            //(BotlibPreferred); a NULL name is the index refresh and is not
            //a map
            if (mapname) BotlibSetMapFailed(lib->botlib);
            //remove all bots using this library
            for (i = 0; i < game.maxclients; i++)
            {
                cl_ent = DF_CLIENTENT(i);
                if (!cl_ent->inuse) continue;
                if (!(cl_ent->flags & FL_BOT)) continue;
                if (botglobals.botstates[i].library == lib)
                {
                    BotDestroy(cl_ent);
                } //end if
            } //end for
        } //end if
    } //end for
} //end of the function BotLib_BotLoadMap
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
int BotLib_BotSetupClient(edict_t *ent, char *userinfo)
{
    char *s;
    bot_library_t *lib;
    bot_settings_t settings;

    lib = GetBotLibrary(ent);
    if (!lib) return false;
    memset(&settings, 0, sizeof(bot_settings_t));
    //
    s = Info_ValueForKey(userinfo, "charfile");
    Q_strlcpy(settings.characterfile, s, sizeof(settings.characterfile));
    //
    s = Info_ValueForKey(userinfo, "charname");
    Q_strlcpy(settings.charactername, s, sizeof(settings.charactername));
    //
    // A botlib whose bots have a skill of their own reads it as the `bot_skill`
    // libvar INSIDE BotSetupClient (the Quake III botlib: be_interface_q2.c
    // Q2BuildBotSettings), so pushed here, immediately before, it is this
    // bot's and nobody else's -- per-bot skill with the ABI unchanged
    // (R-BOT-34).  The value is the bot's `skill` userinfo key, which `addbot`
    // and the menus set, else `botskill`.
    if (lib->botlib && lib->botlib->skills)
        lib->funcs.BotLibVarSet("bot_skill", va("%d", BotSkillOf(userinfo)));
    return lib->funcs.BotSetupClient(DF_ENTCLIENT(ent), &settings);
} //end of the function BotLib_BotSetupClient
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_BotShutdownClient(edict_t *client)
{
    bot_library_t *lib;

    lib = GetBotLibrary(client);
    if (!lib) return;
    lib->funcs.BotShutdownClient(DF_ENTCLIENT(client));
} //end of the function BotLib_BotShutDownClient
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_BotMoveClient(edict_t *oldclient, edict_t *newclient)
{
    bot_library_t *lib;

    lib = GetBotLibrary(oldclient);
    if (!lib) return;
    lib->funcs.BotMoveClient(DF_ENTCLIENT(oldclient), DF_ENTCLIENT(newclient));
} //end of the function BotLib_BotMoveClient
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_BotClientSettings(edict_t *ent)
{
    bot_clientsettings_t settings;
    bot_library_t *lib;

    if (!ent->client)
    {
        gi.dprintf("client %d without client structure\n", DF_ENTCLIENT(ent));
        return;
    } //end if
    //copy the client name
    Q_strlcpy(settings.netname, ent->client->pers.netname, sizeof(settings.netname));
    //client skin
    Q_strlcpy(settings.skin, Info_ValueForKey(ent->client->pers.userinfo, "skin"),
              sizeof(settings.skin));

    // Under arena the skin is how the brain is told about RA2's TEAMS.
    // "Everything the bots need from the old file, re-provided against the
    // real RA2" is the clause, and knowing whose side a player is on is the
    // last of it.
    //
    // `clientsettings[].skin` has exactly two readers inside the brain --
    // BotSameTeam() and BotCTFTeam() -- and BotSameTeam is the whole of the
    // brain's team sense: it decides who is a candidate enemy, and whether a
    // team-mate in the line of fire stops the shot.  Every branch of it
    // compares SKIN STRINGS, so a mod whose teams are not skins has no way to
    // be heard except by answering that question in the currency it is asked
    // in.  RA2's are not: `setteamskin` gives a team its skin only when the
    // arena has more than one player a side, so in a 1v1 arena two opponents
    // wearing the stock male/grunt looked to the brain like team-mates, and in
    // a team arena the model half still differed between a male and a cyborg.
    //
    // So under arena the brain is shown a synthetic skin that IS the team:
    // team-mates match exactly and nobody else can, in the model half and the
    // skin half both, so whichever branch BotSameTeam takes gives the same
    // answer.  A client with no team gets its own client number and is
    // therefore on nobody's side, which is the right answer for the lobby.
    // Nothing else in the game sees this string -- the wire skin, the
    // configstring and the userinfo are untouched.
    if (G_Ruleset() == RULESET_ARENA) {
        int team = ent->client->resp.teamnum;

        if (team >= 0)
            Q_snprintf(settings.skin, sizeof(settings.skin),
                       "ra2team%d/ra2team%d", team, team);
        else
            Q_snprintf(settings.skin, sizeof(settings.skin),
                       "ra2solo%d/ra2solo%d", DF_ENTCLIENT(ent), DF_ENTCLIENT(ent));
    }

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        lib->funcs.BotClientSettings(DF_ENTCLIENT(ent), &settings);
    } //end for
} //end of the function BotLib_BotClientSettings
//==========================================================================
// The brain's client table is only ever written.
//
// BotLib_UpdateAllClientSettings() skips a slot whose edict is not `inuse`,
// and ClientDisconnect clears `inuse` -- so a client that leaves stays in the
// brain's table with its name and its skin until somebody else takes the slot.
// `BotNumTeamMates()` counts by `strlen(clientsettings[i].netname)` and
// `BotSameTeam()` compares that slot's skin, so a departed team-mate goes on
// being counted and avoided for the rest of the level.
//
// The Gladiator donor's `#ifdef BOT` tail on ClientDisconnect says the same
// thing by clearing `pers.netname` and the userinfo skin and pushing the
// result.  This pushes an empty block instead, which has the same effect on
// the brain and does not mutate `pers` behind the back of everything that runs
// after it -- `OSP_clientLeft` reads `pers.netname` two lines later.
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_ClientDisconnected(edict_t *ent)
{
    bot_clientsettings_t settings;
    bot_library_t *lib;

    if (!ent->client) return;

    memset(&settings, 0, sizeof(settings));
    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        lib->funcs.BotClientSettings(DF_ENTCLIENT(ent), &settings);
    } //end for
} //end of the function BotLib_ClientDisconnected
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
static void BotLib_UpdateAllClientSettings(void)
{
    int i;
    edict_t *ent;

    for (i = 0; i < game.maxclients; i++)
    {
        ent = DF_CLIENTENT(i);
        if (!ent->inuse) continue;
        BotLib_BotClientSettings(ent);
    } //end for
} //end of the function BotLib_UpdateAllClientSettings
//==========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_BotSettings(edict_t *bot, bot_settings_t *settings)
{
} //end of the function BotLib_BotSettings
//===========================================================================
// The item index space is the brain's, not the game's.
//
// `bot_updateclient_t.inventory` is 256 ints and the contract says so
// (BOTLIB_MAX_ITEMS, docs/botlib-contract.md).  What the contract did not say is
// what any one of those slots MEANS, and the brain has a very definite opinion:
// its data files are written against `inv.h` out of the 1999 asset pak, where
// slot 10 is the Machinegun and slot 19 is Bullets.  Three places read those
// numbers -- `weapons.c` gives every weapon a `weaponindex` and an `ammoindex`,
// `items.c` gives every pickup an `index`, and every character's `_w.c`/`_i.c`
// switches on them through FuzzyWeight -- so the numbering is not the brain's
// internal business.  It is half of the contract, supplied as data.
//
// `inv.h`'s numbering is baseq2's itemlist with Gladiator's own additions
// appended.  Colosseum's itemlist is five donors merged into one array
//So it agrees for the first six rows and then diverges at the
// seventh: `weapon_grapple` is index 7 here and the Blaster is 7 there, and
// every weapon and every ammo type after it is off by one or more.  A straight
// memcpy therefore showed the brain an inventory in which
//
//     Bullets(19)  <- weapon_hyperblaster   = 1        "one bullet left"
//     Rockets(21)  <- weapon_plasmabeam     = 0        "no rockets"
//     Cells(20)    <- weapon_boomer         = 0        "no cells"
//     Shells(18)   <- weapon_rocketlauncher = 1        "one shell left"
//     Slugs(22)    <- weapon_railgun        = 1        "one slug left"
//
// -- and that is a bot with 200 bullets and 50 rockets in an RA2 round.  The
// consequence is not subtle, because `fw_weap.c` zeroes the weight of any
// weapon whose ammo test fails: the Rocket Launcher, the HyperBlaster, the BFG
// and the whole Xatrix/Rogue set scored zero, and the Super Shotgun's
// `SHELLS >= 2` failed on its "one shell".  Of a nine-weapon arena loadout the
// brain could see six -- Blaster, Shotgun, Machinegun, Chaingun, hand grenades
// and Railgun -- and the Railgun only by accident, because slot 16 lands on
// `weapon_grenadelauncher` and an arena that grants the GL therefore also
// grants the brain its Railgun.  Which of the six a bot settles on is then an
// accident of that accident: measured on q2dm1 arena 1 with three characters,
// 631 of 879 fighting samples chose the Railgun and not one chose anything from
// the machinegun family; with the GL left out of `weapons:`, twelve of the
// seventeen stock weight files pick the Machinegun instead.  Either way it is
// the same defect and it is not the character file talking.
//
// So the adapter translates.  The table is the brain's slot on the left and the
// game's own classname on the right, and it is resolved through
// FindItemByClassname() -- not written out as numbers -- because the game's
// numbering is the thing that moves: add an item to the itemlist and this keeps
// working, hardcode 12 and it breaks silently the next time somebody merges a
// mission pack.  A row whose item this build does not have resolves to 0 and
// stays 0, which is the truth ("the bot does not have one") rather than a
// wrong number.
//
// Two slots are deliberately absent.  INVENTORY_HEALTH (41) is written by the
// brain itself out of `stats[STAT_HEALTH]`, and everything from
// ENEMY_HORIZONTAL_DIST (200) up is derived by BotUpdateInventory /
// BotUpdateBattleInventory after this copy lands -- so the game must not put an
// item in either, and the zero-fill below is what guarantees it.
//===========================================================================
static const struct {
    // The botlib's slot, per botlib: Gladiator's is inv.h out of pak7.pak, the
    // Quake III botlib's is its own assets/botfiles/inv.h.  The two agree on
    // every slot but two -- the Q3 botlib's inv.h was derived from the 1999
    // GAME's itemlist, where the Trap precedes the Magslugs, and Gladiator's
    // inv.h names them the other way round -- so those two rows differ and
    // the rest repeat themselves, which is the point of writing both: a data
    // contract is checked by reading it, and a second numbering kept as a
    // list of exceptions is one nobody reads (R-BOT-31).
    int         slot[BOTLIB_COUNT];
    const char *classname;      // ...and what Colosseum calls the same item
} botinventory[] = {
    { {  1,  1 }, "item_armor_body" },
    { {  2,  2 }, "item_armor_combat" },
    { {  3,  3 }, "item_armor_jacket" },
    { {  4,  4 }, "item_armor_shard" },
    { {  5,  5 }, "item_power_screen" },
    { {  6,  6 }, "item_power_shield" },
    { {  7,  7 }, "weapon_blaster" },
    { {  8,  8 }, "weapon_shotgun" },
    { {  9,  9 }, "weapon_supershotgun" },
    { { 10, 10 }, "weapon_machinegun" },
    { { 11, 11 }, "weapon_chaingun" },
    { { 12, 12 }, "ammo_grenades" },
    { { 13, 13 }, "weapon_grenadelauncher" },
    { { 14, 14 }, "weapon_rocketlauncher" },
    { { 15, 15 }, "weapon_hyperblaster" },
    { { 16, 16 }, "weapon_railgun" },
    { { 17, 17 }, "weapon_bfg" },
    { { 18, 18 }, "ammo_shells" },
    { { 19, 19 }, "ammo_bullets" },
    { { 20, 20 }, "ammo_cells" },
    { { 21, 21 }, "ammo_rockets" },
    { { 22, 22 }, "ammo_slugs" },
    { { 23, 23 }, "item_quad" },
    { { 24, 24 }, "item_invulnerability" },
    { { 25, 25 }, "item_silencer" },
    { { 26, 26 }, "item_breather" },
    { { 27, 27 }, "item_enviro" },
    { { 28, 28 }, "item_ancient_head" },
    { { 29, 29 }, "item_adrenaline" },
    { { 30, 30 }, "item_bandolier" },
    { { 31, 31 }, "item_pack" },
    { { 32, 32 }, "key_data_cd" },
    { { 33, 33 }, "key_power_cube" },
    { { 34, 34 }, "key_pyramid" },
    { { 35, 35 }, "key_data_spinner" },
    { { 36, 36 }, "key_pass" },
    { { 37, 37 }, "key_blue_key" },
    { { 38, 38 }, "key_red_key" },
    { { 39, 39 }, "key_commander_head" },
    { { 40, 40 }, "key_airstrike_target" },
    // 41 is Gladiator's INVENTORY_HEALTH and that botlib's own.  The Quake III
    // botlib keeps its health and armour in 28 and 29 instead, and writes them
    // itself after this copy lands -- the rows there are the Ancient Head and
    // the Adrenaline, which no inventory ever holds, so they reach it as 0.
    { { 42, 42 }, "weapon_grapple" },
    { { 43, 43 }, "item_flag_team1" },
    { { 44, 44 }, "item_flag_team2" },
    { { 45, 45 }, "item_tech1" },
    { { 46, 46 }, "item_tech2" },
    { { 47, 47 }, "item_tech3" },
    { { 48, 48 }, "item_tech4" },
    { { 49, 49 }, "weapon_boomer" },
    { { 50, 50 }, "weapon_phalanx" },
    { { 51, 52 }, "ammo_magslug" },
    { { 52, 51 }, "ammo_trap" },
    { { 53, 53 }, "item_quadfire" },
    { { 54, 54 }, "key_green_key" },
    { { 55, 55 }, "weapon_etf_rifle" },
    { { 56, 56 }, "weapon_proxlauncher" },
    { { 57, 57 }, "weapon_plasmabeam" },
    { { 58, 58 }, "weapon_chainfist" },
    { { 59, 59 }, "weapon_disintegrator" },
    { { 60, 60 }, "ammo_flechettes" },
    { { 61, 61 }, "ammo_prox" },
    { { 62, 62 }, "ammo_tesla" },
    { { 63, 63 }, "ammo_nuke" },
    { { 64, 64 }, "ammo_disruptor" },
    { { 65, 65 }, "item_ir_goggles" },
    { { 66, 66 }, "item_double" },
    { { 67, 67 }, "item_compass" },
    { { 68, 68 }, "item_sphere_vengeance" },
    { { 69, 69 }, "item_sphere_hunter" },
    { { 70, 70 }, "item_sphere_defender" },
    { { 71, 71 }, "item_doppleganger" },
    // 72 is INVENTORY_TAGTOKEN.  The itemlist row has no classname -- the Tag
    // token is never placed by a map -- so it is the one row that has to be
    // found by pickup_name, which BotResolveInventoryMap() falls back to where
    // the classname lookup comes back empty.
    { { 72, 72 }, "Tag Token" },
    { { 73, 73 }, "key_nuke_container" },
    { { 74, 74 }, "key_nuke" },
};

// ENEMY_HORIZONTAL_DIST, the lowest slot the brain derives for itself.
// Everything from here up is written by BotUpdateInventory /
// BotUpdateBattleInventory after the game's copy lands, so the game must never
// put an item there.
#define BOTLIB_FIRST_DERIVED_SLOT   200

// The resolved tables, one per botlib: the game's ITEM_INDEX for each of that
// botlib's slots, or 0 where this build has no such item.  itemlist is
// compile-time constant, so one resolution serves every map -- but not one at
// load time, because FindItemByClassname() walks `game.num_items` and
// InitItems() is what sets it.
static int botinvindex[BOTLIB_COUNT][BOTLIB_MAX_ITEMS];
static bool botinvresolved;

static void BotResolveInventoryMap(void)
{
    const gitem_t *it;
    int i, b, missing = 0;

    memset(botinvindex, 0, sizeof(botinvindex));

    for (i = 0; i < q_countof(botinventory); i++)
    {
        it = FindItemByClassname(botinventory[i].classname);
        if (!it) it = FindItem(botinventory[i].classname);
        if (!it)
        {
            missing++;
            continue;
        } //end if
        for (b = 0; b < BOTLIB_COUNT; b++)
        {
            int slot = botinventory[i].slot[b];

            // The derived range is the botlib's to write and nobody else's, so
            // a row that reached into it would be a silent corruption of
            // ENEMY_HORIZONTAL_DIST or a powerup timer rather than a wrong
            // inventory.  Refused loudly instead.
            if (slot < 1 || slot >= BOTLIB_FIRST_DERIVED_SLOT)
            {
                gi.dprintf("botlib inventory map: %s slot %d for %s is out of "
                           "range, dropped\n", botlibs[b].id, slot,
                           botinventory[i].classname);
                continue;
            } //end if
            botinvindex[b][slot] = ITEM_INDEX(it);
        } //end for
    } //end for

    // Said once, because a row this build genuinely does not have is legal and
    // a row MISSPELLED here looks exactly the same from the brain's side: it
    // reads a slot that is always zero and quietly stops using a weapon.
    gi.dprintf("Colosseum: botlib inventory map -- %d of %d slots resolved\n",
               (int)q_countof(botinventory) - missing,
               (int)q_countof(botinventory));

    botinvresolved = true;
} //end of the function BotResolveInventoryMap

//===========================================================================
// Fill the brain's 256-slot inventory from the game's, one named slot at a
// time.  The zero-fill is load-bearing twice over: it keeps the game out of the
// derived slots at 200+, and it makes "this build has no Doppleganger" read as
// "the bot has no Doppleganger".
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotFillInventory(int *out, const int *inventory,
                             const botlib_t *botlib)
{
    const int *index;
    int i;

    if (!botinvresolved) BotResolveInventoryMap();
    index = botinvindex[botlib ? botlib->num : BOTLIB_GLADIATOR];

    memset(out, 0, BOTLIB_MAX_ITEMS * sizeof(int));

    for (i = 0; i < BOTLIB_MAX_ITEMS; i++)
    {
        if (index[i]) out[i] = inventory[index[i]];
    } //end for
} //end of the function BotFillInventory

//===========================================================================
// `sv botinv` -- what the brain SEES, in the brain's own numbering.
//
// This slot mismatch is invisible to every other instrument, and that is the
// whole reason this exists.  `sv inventory` prints the GAME's itemlist and its indices, which
// were never wrong.  `sv arenadump` prints the round machine.  The bot's own HUD
// is a person's channel and a bot has none.  None of them can say that the slot
// the brain reads for Bullets holds the answer to a different question -- so the
// dump is written in inv.h's terms and reads through exactly the path
// BotLib_BotUpdateClient uses.
//
// The two ammo lines are the ones that decide a fight: `fw_weap.c` zeroes a
// weapon's weight when its ammo slot reads below the threshold, so a `brain`
// row of ones under a `game` row of hundreds is a bot that has been left with
// two or three weapons out of nine.  The arena columns are the fire gate's:
// `hold` is 1 while the round is not being fought, and `asked`/`dropped` count
// what the brain wanted to fire then and how much of it the gate took away.
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotInventoryDump(void)
{
    static const struct { int slot; const char *name; } weapons[] = {
        {  7, "blaster" }, {  8, "shotgun" }, {  9, "sshotgun" },
        { 10, "mgun" },    { 11, "cgun" },    { 13, "glaunch" },
        { 14, "rlaunch" }, { 15, "hyperbl" }, { 16, "railgun" },
        { 17, "bfg" },     { 42, "grapple" },
    };
    // The ammo rows carry the game's OWN classname beside the brain's slot, so
    // the dump can print the two answers next to each other: what the brain
    // reads at slot 19, and how many bullets the client actually has.  One
    // line under the other is the mismatch in a form nobody has to reason
    // about -- and the `game` line is also the record of what a countdown
    // cost, because give_ammo() hands out a known figure and only firing takes
    // it away.
    static const struct { int slot; const char *name; const char *classname; } ammo[] = {
        { 18, "shells",   "ammo_shells" },
        { 19, "bullets",  "ammo_bullets" },
        { 20, "cells",    "ammo_cells" },
        { 21, "rockets",  "ammo_rockets" },
        { 22, "slugs",    "ammo_slugs" },
        { 12, "grenades", "ammo_grenades" },
    };
    static const char *states[] = {
        "warmup", "countdown", "fighting", "roundend",
        "intermission", "results", "nextround"
    };
    int inventory[BOTLIB_MAX_ITEMS];
    edict_t *ent;
    int i, j;

    for (i = 0; i < game.maxclients; i++)
    {
        ent = DF_CLIENTENT(i);
        if (!ent->inuse) continue;
        if (!(ent->flags & FL_BOT)) continue;
        if (!ent->client) continue;

        //in the numbering of the botlib THIS bot runs on
        BotFillInventory(inventory, ent->client->pers.inventory,
                         botglobals.botstates[i].library ?
                         botglobals.botstates[i].library->botlib : NULL);

        gi.dprintf("%3d: %-16s ", i, ent->client->pers.netname);
        if (G_Ruleset() == RULESET_ARENA)
        {
            int ctx = ent->client->resp.context;

            gi.dprintf("arena %-2d %-10s hold=%d ", ctx,
                       (ctx >= 0 && ctx <= num_arenas) ? states[arenas[ctx].state] : "?",
                       !RA_RoundFighting(ent));
        } //end if
        gi.dprintf("weapon %-16s fire asked %d dropped %d\n",
                   ent->client->pers.weapon ?
                   ent->client->pers.weapon->pickup_name : "-",
                   botglobals.botstates[i].firecalls,
                   botglobals.botstates[i].firedrops);

        gi.dprintf("     brain   ");
        for (j = 0; j < q_countof(weapons); j++)
            gi.dprintf(" %s %d", weapons[j].name, inventory[weapons[j].slot]);
        gi.dprintf("\n     brain   ");
        for (j = 0; j < q_countof(ammo); j++)
            gi.dprintf(" %s %d", ammo[j].name, inventory[ammo[j].slot]);
        gi.dprintf("\n     game    ");
        for (j = 0; j < q_countof(ammo); j++)
        {
            const gitem_t *it = FindItemByClassname(ammo[j].classname);

            gi.dprintf(" %s %d", ammo[j].name,
                       it ? ent->client->pers.inventory[ITEM_INDEX(it)] : -1);
        } //end for
        gi.dprintf("\n");
    } //end for

    gi.dprintf("%d bot%s\n", botglobals.numbots,
               botglobals.numbots == 1 ? "" : "s");
} //end of the function BotInventoryDump
//===========================================================================
// What the Quake III botlib reads off the HUD, and the half of it that is not
// on the HUD at all.
//
// Gladiator's botlib is handed `ps.stats` as it stands, which is what the 1999
// game handed it under each ruleset.  The Quake III botlib reads nine slots
// (be_interface_q2.c Q2BotUpdateClient): 1 health, 4 the armour icon, 9 and 10
// the powerup timer, 14 frags -- all of them in the 0..15 every ruleset leaves
// alone (g_stats.h, clause 1) -- and four more on every ruleset alike:
//
//   * 22 and 23, Threewave's STAT_CTF_JOINED_TEAM1_PIC and _TEAM2_PIC, as the
//     bot's CTF team.  Only `ctf` puts them there; under the OSP four 22 is
//     the resist rune and 23 the strength rune (g_stats.h), so a bot holding
//     either was on a CTF team in a game that has none.  So they are copied
//     under `ctf` only, out of the stat map rather than by number.
//   * 28 and 29, which the backport's own game fills with who last hurt the
//     bot and how (its game_q2/bl_main.c), for the hit chats -- in slots no
//     1999 HUD used, and that this tree's do: `ctf`'s match and id-view
//     colour, the OSP four's second powerup timer.  So they are written here,
//     from the record T_Damage keeps (BotClientHurt), in the botlib's own
//     convention -- 0 is "nobody", which client 0 shares, as it does in Quake
//     III -- and the means of death in its numbering (BotQ3MeansOfDeath).
//
// Everything else is zero, which is what the botlib reads as "not there".
//===========================================================================
static int BotQ3MeansOfDeath(int mod)
{
    // The Q3 botlib's numbering is the 1999 Gladiator game's (its
    // botlib/ai_q2_compat.h, from gladq2_src g_local.h), which agrees with
    // this tree's up to MOD_TARGET_BLASTER and then does not: Threewave's
    // grapple is 34 there and Ground Zero's and the Reckoning's follow it, one
    // further on.  By name, as the inventory is (BotResolveInventoryMap), so a
    // renumbering here cannot shift it silently.
    static const struct { int game, botlib; } mods[] = {
        { MOD_GRAPPLE,          34 },
        { MOD_RIPPER,           35 },
        { MOD_PHALANX,          36 },
        { MOD_BRAINTENTACLE,    37 },
        { MOD_BLASTOFF,         38 },
        { MOD_GEKK,             39 },
        { MOD_TRAP,             40 },
        { MOD_TRAP_SPLASH,      40 },   // R-MP-27: the trap, to the botlib
        { MOD_CHAINFIST,        41 },
        { MOD_DISINTEGRATOR,    42 },
        { MOD_ETF_RIFLE,        43 },
        { MOD_BLASTER2,         44 },
        { MOD_HEATBEAM,         45 },
        { MOD_TESLA,            46 },
        { MOD_PROX,             47 },
        { MOD_NUKE,             48 },
        { MOD_VENGEANCE_SPHERE, 49 },
        { MOD_HUNTER_SPHERE,    50 },
        { MOD_DEFENDER_SPHERE,  51 },
        { MOD_TRACKER,          52 },
        { MOD_DBALL_CRUSH,      53 },
        { MOD_DOPPLE_EXPLODE,   54 },
        { MOD_DOPPLE_VENGEANCE, 55 },
        { MOD_DOPPLE_HUNTER,    56 },
    };
    int i;

    mod &= ~MOD_FRIENDLY_FIRE;
    if (mod >= MOD_UNKNOWN && mod <= MOD_TARGET_BLASTER)
        return mod;
    for (i = 0; i < q_countof(mods); i++)
    {
        if (mods[i].game == mod) return mods[i].botlib;
    } //end for
    return MOD_UNKNOWN;
} //end of the function BotQ3MeansOfDeath

static void BotQ3Stats(edict_t *bot, short *out)
{
    bot_state_t *bs = &botglobals.botstates[DF_ENTCLIENT(bot)];

    memset(out, 0, BOTLIB_MAX_STATS * sizeof(short));
    memcpy(out, bot->client->ps.stats, 16 * sizeof(short));
    if (G_Ruleset() == RULESET_CTF)
    {
        out[22] = G_GetStat(bot, SID_CTF_JOINED_TEAM1_PIC);
        out[23] = G_GetStat(bot, SID_CTF_JOINED_TEAM2_PIC);
    } //end if
    out[28] = bs->lasthurt_client < 0 ? 0 : bs->lasthurt_client;
    out[29] = BotQ3MeansOfDeath(bs->lasthurt_mod);
} //end of the function BotQ3Stats
//===========================================================================
// T_Damage reports a hit on a client here, at the point its damage is about to
// land -- past godmode, the protections and the team rules, which is where
// Quake III's own G_Damage records `lasthurt_client`.  Kept for bots only: the
// record is read by a botlib, and a person has none.  `attacker` is the world,
// a monster or a client; only a client is somebody to talk back to.
//===========================================================================
void BotClientHurt(edict_t *targ, edict_t *attacker, int mod)
{
    bot_state_t *bs;

    if (!targ->client || !(targ->flags & FL_BOT) || !botglobals.botstates)
        return;
    bs = &botglobals.botstates[DF_ENTCLIENT(targ)];
    bs->lasthurt_client = (attacker && attacker->client) ? DF_ENTCLIENT(attacker) : -1;
    bs->lasthurt_mod = mod;
} //end of the function BotClientHurt
//==========================================================================
// sends a client (state) update to the bot library
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//==========================================================================
void BotLib_BotUpdateClient(edict_t *bot)
{
    bot_updateclient_t buc;
    bot_library_t *lib;
    int i;

    if (!bot->inuse) return;
    lib = GetBotLibrary(bot);
    if (!lib) return;

    if (!bot->client)
    {
        gi.dprintf("client %d without client structure\n", DF_ENTCLIENT(bot));
        return;
    } //end if
    //movement type
    buc.pm_type = bot->client->ps.pmove.pm_type;
    //origin of the bot
    VectorCopy(bot->s.origin, buc.origin);
    //velocity of the bot
    VectorCopy(bot->velocity, buc.velocity);
    //pm_flags
    buc.pm_flags = bot->client->ps.pmove.pm_flags;
    // pm_time, and the UNIT is the whole line.  `bot_updateclient_t.pm_time` is
    // the frozen 1999 botlib ABI (botlib.h): a byte, one unit per 8 ms.
    // `ps.pmove.pm_time` is in those same units on a plain server and in
    // MILLISECONDS on one that negotiated protocol extensions -- which is why
    // every hold in this tree is written `<ms> >> PM_TIME_SHIFT`.  This site
    // reads the field instead of writing it and was missed by that conversion,
    // so an extended server handed the Gladiator library a millisecond count to
    // read as tics and every hold the brain saw ran EIGHT TIMES LONG: 1280 ms
    // for a teleport, 1600 ms for a spawn.
    //
    // `3 - PM_TIME_SHIFT` is the inverse: 0 on a plain server, 3 on an extended
    // one.  The clamp is not decoration -- extended pm_time is a uint16_t and
    // the engine's own waterjump hold is 2040 ms, which does not survive the
    // byte on its own.  From `osp-tourney@81429c0`.
    buc.pm_time = min(bot->client->ps.pmove.pm_time >> (3 - PM_TIME_SHIFT), 255);
    //gravity
    buc.gravity = sv_gravity->value;
    //delta_angles (NOTE: the bot->client->ps.pmove.delta_angles are of type short)
    VectorCopy(bot->client->ps.pmove.delta_angles, buc.delta_angles);
    //====================================
    //view angles
    VectorClear(buc.viewangles);
    //view offset
    VectorCopy(bot->client->ps.viewoffset, buc.viewoffset);
    //kick angles
    VectorCopy(bot->client->ps.kick_angles, buc.kick_angles);
    //gun angles
    VectorCopy(bot->client->ps.gunangles, buc.gunangles);
    //gun offset
    VectorCopy(bot->client->ps.gunoffset, buc.gunoffset);
    //gun index
    buc.gunindex = bot->client->ps.gunindex;
    //gun frame
    buc.gunframe = bot->client->ps.gunframe;
    //blend
    for (i = 0; i < 4; i++) buc.blend[i] = bot->client->ps.blend[i];
    //field of vision
    buc.fov = bot->client->ps.fov;
    //rdflags
    buc.rdflags = bot->client->ps.rdflags;
    //
    // MAX_STATS is 64 here and the contract's bot_updateclient_t
    // still carries the 1999 array, so the copy is bounded by the SMALLER of
    // the two.  A memcpy of MAX_STATS shorts into a 32-entry member is how a
    // struct that "obviously matches" overruns.
    //
    // ...and that is Gladiator's view.  The Quake III botlib reads five slots
    // above 15 that Gladiator's does not, and reads them on every ruleset, so
    // it is shown a view of its own (BotQ3Stats, R-BOT-31).
    if (lib->botlib && lib->botlib->num == BOTLIB_Q3)
        BotQ3Stats(bot, buc.stats);
    else
        memcpy(buc.stats, bot->client->ps.stats,
               min(q_countof(buc.stats), q_countof(bot->client->ps.stats)) * sizeof(short));
    //====================================
    //inventory, translated into the brain's index space.  The
    //bounded memcpy that was here answered a different question -- two arrays of different
    //LENGTHS -- and could not answer this one, which is two arrays of the same
    //length whose slots mean different things.
    BotFillInventory(buc.inventory, bot->client->pers.inventory, lib->botlib);
    //update the client
    lib->funcs.BotUpdateClient(DF_ENTCLIENT(bot), &buc);
    //====================================
    BotSetPMoveState(bot);
} //end of the function BotLib_BotUpdateClient
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
// Defined beside BotInitLibrary, which is the other caller.
static void BotRulesetLibVars(bot_library_t *lib);

void BotLib_BotStartFrame(float time)
{
    bot_library_t *lib;

    //a changed `botnametag` first, so the names sent below are the new ones
    //(R-BOT-37)
    BotNameTagFrame();
    //NOTE: not really nice to put this call here ... but it's functional
    BotLib_UpdateAllClientSettings();
    //
    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        //set the dmflags
        lib->funcs.BotLibVarSet("dmflags", dmflags->string);
        //...and everything else a person can change mid-map
        BotRulesetLibVars(lib);
        //start the server frame
        lib->funcs.BotStartFrame(time);
    } //end for
} //end of the function BotLib_BotStartFrame
//===========================================================================
// The rune -> tech translation, expressed against a table whose size
// is a runtime fact.  The brain has no concept of an OSP rune; it does know
// CTF's techs, so a rune is shown to it wearing the matching tech's model.
// Only under tourney, and only when runes are actually in play.
//
// The index is the one BotPrecache registered for the level.  It used to be
// searched for by name among the models the GAME had registered, and under the
// OSP four nothing registers a CTF model -- CTFPrecache returns unless the
// ruleset is ctf -- so the translation never fired, after scanning up to 8192
// names per rune per frame, and the brain matched every rune as the default
// runes_model's item_ancient_head.
//===========================================================================
static int BotRuneModelindex(edict_t *ent)
{
    static const int rune_slots[5] = {
        SID_OSP_RUNE_RESIST, SID_OSP_RUNE_STRENGTH, SID_OSP_RUNE_HASTE,
        SID_OSP_RUNE_REGEN, SID_OSP_RUNE_VAMPIRE
    };
    int i;

    if (!G_IsOspRuleset() || !BotTourneyRunes())
        return 0;
    if (!ent->item || !(ent->item->flags & IT_RUNE))
        return 0;
    for (i = 0; i < 5; i++)
    {
        if (ent->item->quantity != rune_slots[i]) continue;
        //0 for RUNE_VAMPIRE, which has no tech (OSP has five runes and
        //Threewave four techs), and for runes switched on after the brain was
        //handed this map: it learns its item models at the map load alone
        return bot_tech_modelindexes[i];
    } //end for
    return 0;
}
//===========================================================================
// sends an entity update to the bot library
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotUpdateEntity(edict_t *ent)
{
    bot_updateentity_t bue;
    bot_library_t *lib;
    int tech;

    VectorCopy(ent->s.origin, bue.origin);
    VectorCopy(ent->s.angles, bue.angles);
    VectorCopy(ent->s.old_origin, bue.old_origin);
    VectorCopy(ent->mins, bue.mins);
    VectorCopy(ent->maxs, bue.maxs);
    bue.solid = ent->solid;
    bue.modelindex = ent->s.modelindex;
    bue.modelindex2 = ent->s.modelindex2;
    bue.modelindex3 = ent->s.modelindex3;
    bue.modelindex4 = ent->s.modelindex4;
    bue.frame = ent->s.frame;
    bue.skinnum = ent->s.skinnum;
    bue.effects = ent->s.effects;
    bue.renderfx = ent->s.renderfx;
    bue.sound = ent->s.sound;
    bue.event = ent->s.event;

    tech = BotRuneModelindex(ent);
    if (tech) bue.modelindex = tech;

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        if (lib->funcs.BotLibraryInitialized())
        {
            lib->funcs.BotUpdateEntity(DF_ENTNUMBER(ent), &bue);
        } //end if
    } //end for
    //if this is a client
    if (ent->client)
    {
        //if the entity has a sound
        if (ent->s.sound)
        {
            //send the sound seperately
            BotLib_BotAddSound(ent, CHAN_AUTO, ent->s.sound, 1.0f, ATTN_IDLE, 0);
        } //end if
    } //end if
} //end of the function BotLib_BotUpdateEntity
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotAddSound(edict_t *ent, int channel, int soundindex, float volume, float attenuation, float timeofs)
{
    bot_library_t *lib;
    int entnum;

    // The donor's bound is the 1999 constant 255.  It is the SOUND TABLE's
    // bound, which is a runtime fact, and the brain is handed the
    // whole table at BotLoadMap -- so clamping at 255 would hide every sound
    // above it on an extended server rather than reporting anything.
    if (soundindex < 0 || soundindex >= bot_max_soundindexes)
    {
        return;
    } //end if
    entnum = DF_ENTNUMBER(ent);
    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        if (lib->funcs.BotLibraryInitialized())
        {
            lib->funcs.BotAddSound(ent->s.origin, entnum, channel, soundindex, volume, attenuation, timeofs);
        } //end if
    } //end for
} //end of the function BotLib_BotAddSound
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotAddPointLight(vec3_t origin, int ent, float radius, float r, float g, float b, float time, float decay)
{
    bot_library_t *lib;

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        if (lib->funcs.BotLibraryInitialized())
        {
            lib->funcs.BotAddPointLight(origin, ent, radius, r, g, b, time, decay);
        } //end if
    } //end for
} //end of the function BotLib_BotAddPointLight
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotAI(edict_t *bot, float thinktime)
{
    bot_library_t *lib;

    if (botglobals.nobotai) return;

    lib = GetBotLibrary(bot);
    if (!lib) return;
    lib->funcs.BotAI(DF_ENTCLIENT(bot), thinktime);
} //end of the function BotLib_BotAI
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLib_BotConsoleMessage(edict_t *bot, int type, char *message)
{
    bot_library_t *lib;

    lib = GetBotLibrary(bot);
    if (!lib) return;
    lib->funcs.BotConsoleMessage(DF_ENTCLIENT(bot), type, message);
} //end of the function BotLib_BotConsoleMessage
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
int BotLib_Test(int parm0, char *parm1, vec3_t parm2, vec3_t parm3)
{
    bot_library_t *lib;

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        lib->funcs.Test(parm0, parm1, parm2, parm3);
    } //end for
    return 0;
} //end of the function BotLib_Test

//==========================================================================
//
// functions exported to the bot library
//
//==========================================================================

//===========================================================================
// stores the new bot input
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotLibImport_BotInput(int client, bot_input_t *bi)
{
    if (client < 0 || client >= game.maxclients)
    {
        gi.dprintf("BotInput: client number out of range\n");
        return;
    } //end if
    memcpy(&botglobals.botinputs[client], bi, sizeof(bot_input_t));
    botglobals.botnewinput[client] = true;
} //end of the function BotLibImport_BotInput
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotLibImport_Print(int type, char *fmt, ...)
{
    char str[MAX_STRING_CHARS];
    char warning[64] = "Warning: ";
    char error[64] = "Error: ";
    char fatal[64] = "Fatal: ";
    va_list ap;

    // Q_vsnprintf, not vsprintf: this is the brain's own format string and its
    // own arguments, and a 2 KiB stack buffer with no bound is how a brain bug
    // becomes a server bug.
    va_start(ap, fmt);
    Q_vsnprintf(str, sizeof(str), fmt, ap);
    va_end(ap);

    switch(type)
    {
        case PRT_MESSAGE:
        {
            gi.dprintf("%s", str);
            break;
        } //end case
        case PRT_WARNING:
        {
            StringMakeGreen(warning);
            gi.dprintf("%s%s", warning, str);
            break;
        } //end case
        case PRT_ERROR:
        {
            StringMakeGreen(error);
            gi.dprintf("%s%s", error, str);
            break;
        } //end case
        case PRT_FATAL:
        {
            StringMakeGreen(fatal);
            gi.dprintf("%s%s", fatal, str);
            break;
        } //end case
        case PRT_EXIT:
        {
            StringMakeGreen(str);
            gi.error("Exit: %s", str);
        } //end case
        default:
        {
            gi.dprintf("unknown print type\n");
            break;
        } //end case
    } //end switch
} //end of the function BotLibImport_Print
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void *BotLibImport_GetMemory(int size)
{
    void *ptr;
    //NOTE: don't use TAG_LEVEL, because all that memory will be freed
    //      at level changes. The game library doesn't change during level
    //      changes except for a LoadMap call. The game library assumes
    //      the allocated memory will stay during level changes, so the
    //      memory should not be freed in the game dll.
    if (size <= 0)
    {
        gi.dprintf("botlib asked for %d bytes\n", size);
        return NULL;
    } //end if
    ptr = gi.TagMalloc(size, TAG_GAME);
    if (!ptr)
    {
        gi.error("out of memory\n");
    } //end if
    return ptr;
} //end of the function BotLibImport_GetMemory
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotLibImport_FreeMemory(void *ptr)
{
    if (ptr) gi.TagFree(ptr);
} //end of the function BotLibImport_FreeMemory
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotFillTrace(bsp_trace_t *out, vec3_t start, vec3_t mins, vec3_t maxs,
                         vec3_t end, int passent, int contentmask)
{
    trace_t trace;
    edict_t *p;

    //just for the errors
    memset(out, 0, sizeof(*out));
    //check for valid passent entity number
    if (passent < 0 || passent >= game.maxentities)
    {
        gi.dprintf("BotLibTrace: invalid passent\n");
        return;
    } //end if
    p = DF_NUMBERENT(passent);
    //
    trace = gi.trace(start, mins, maxs, end, p, contentmask);
    // Must tolerate a null trace.surface.  Q2PRO returns one for a
    // trace that hit nothing, and the donor memcpy'd through it unguarded.
    if (trace.surface)
    {
        memcpy(out->surface.name, trace.surface->name, sizeof(out->surface.name));
        out->surface.flags = trace.surface->flags;
        out->surface.value = trace.surface->value;
    } //end if
    out->allsolid = trace.allsolid;
    out->startsolid = trace.startsolid;
    out->fraction = trace.fraction;
    VectorCopy(trace.endpos, out->endpos);
    out->ent = trace.ent ? DF_ENTNUMBER(trace.ent) : 0;
    out->contents = trace.contents;
    memcpy(&out->plane, &trace.plane, sizeof(cplane_t));
}

// See the long comment on the Trace slot in botlib.h: by value on
// every target, which is the published contract's spelling and, since
// gladiator-bot-restored 57ce85a3, the brain's on every target too.  No
// q_gameabi -- the brain's side carries no attribute, and the two have to agree.
static bsp_trace_t BotLibImport_Trace(vec3_t start, vec3_t mins, vec3_t maxs,
                                      vec3_t end, int passent, int contentmask)
{
    bsp_trace_t bsptrace;

    BotFillTrace(&bsptrace, start, mins, maxs, end, passent, contentmask);
    return bsptrace;
} //end of the function BotLibImport_Trace

//==========================================================================
//
// bot library loading, initialization etc.
//
//==========================================================================

//===========================================================================
// See docs/botlib-contract.md.  The set is fixed -- no new libvar
// may be invented, because the brain would ignore it -- and the ruleset chooses
// among the existing ones.  Pushed before BotSetupLibrary.
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotSetVarIfSet(bot_library_t *lib, const char *name, const char *value)
{
    cvar_t *cvar = gi.cvar(name, "", 0);

    if (cvar && cvar->value) lib->funcs.BotLibVarSet((char *)name, (char *)value);
}

// Basedir, gamedir and cddir must resolve under Q2PRO, where `gamedir`
// is CVAR_ROM|CVAR_SERVERINFO and `basedir` may not exist at all.  Where they
// cannot be derived they come from FILESYSTEM_API_V1 and the library says so
// once at load.
static void BotSetPathVars(bot_library_t *lib)
{
    static bool said;
    const char *basedir, *gamedir;
    cvar_t *cvar;

    basedir = G_FsBaseDir();
    gamedir = G_FsGameDir();

    lib->funcs.BotLibVarSet("basedir", (char *)basedir);
    lib->funcs.BotLibVarSet("gamedir", (char *)gamedir);
    cvar = gi.cvar("cddir", "", 0);
    lib->funcs.BotLibVarSet("cddir", cvar ? cvar->string : "");

    if (!said)
    {
        gi.dprintf("Colosseum: botlib paths -- basedir \"%s\", gamedir "
                   "\"%s\"\n", basedir, gamedir);
        said = true;
    } //end if
}

//===========================================================================
// The ruleset's own libvars, and they are asked every frame.
//
// This block used to run once, inside BotInitLibrary, which is right for the
// four that cannot move (`ctf`, `ra`, `xatrix`, `rogue` are the resolved
// ruleset and the content layers, latched for the life of the map).  It is
// wrong for these five, because every one of them is derived from something a
// person can change while the map is running: `ctf_hook` and `laserhook` are
// cvars an operator sets, tourney's `usehook`/`teamplay`/`runes` follow
// `hook_enable`, `match_mode` and `rune_stat`, and ctf's `techs` follows a
// DMFLAG.  The game re-reads all of them every time it uses them -- CTFHook_f
// tests the cvar itself -- so the brain was the only party still acting on the
// value the map started with.
//
// `dmflags` was already pushed here every frame and is the precedent: the same
// loop, four lines up.  The donor's answer was narrower and is the other half
// of the same thought -- Gladiator's own `bl_main.c` pushes `usehook` once,
// from its `#ifdef ZOID` block, through BotLib_BotLibVarSet.  Refreshing on
// the frame covers that row and every other way the cvar can move, so the
// wrapper goes.
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotRulesetLibVars(bot_library_t *lib)
{
    IG_BotLibVars(lib); // IG: the Q3 bots' hook (IG-6); first, the OSP arm returns early
    //
    // The libvar block.  Under the OSP four these come from hook_enable and
    // rune_stat; under ctf from Threewave's own `ctf_hook` -- and not from
    // `laserhook`, which is a cable rendering here and a movement model to the
    // brain (see below); under arena from arena.cfg's `grapple:` key, which is
    // the switch the item and the offhand think both obey.
    if (G_IsOspRuleset()) {
        lib->funcs.BotLibVarSet("usehook", BotTourneyHook() ? "1" : "0");
        lib->funcs.BotLibVarSet("laserhook", BotTourneyHook() ? "1" : "0");
        // RULESET_TDM alone, and not any of the three predicates that look
        // like it.
        //
        // This was `m_mode == MODE_TEAM` and the set of one mode it selected is
        // the set of one ruleset selected here.  `duel` is two teams of one, the
        // brain has no ally, and `teamplay 0` is the right answer there -- the
        // brain compares whole SKIN STRINGS when this is set, so two duellists
        // who happen to pick the same model become team-mates and stop shooting
        // each other.
        //
        // G_IsOspRuleset() is true under `duel`.  So is OSP_IsTeams().  So is
        // G_TeamplayEnabled(), which is ruleset-derived precisely
        // because `duel` IS team play -- to the game.  Not to the brain.
        lib->funcs.BotLibVarSet("teamplay",
                                G_Ruleset() == RULESET_TDM ? "1" : "0");
        lib->funcs.BotLibVarSet("runes", BotTourneyRunes() ? "1" : "0");
        lib->funcs.BotLibVarSet("techs", "0");
        return;
    }

    switch (G_Ruleset()) {
    case RULESET_CTF:
        lib->funcs.BotLibVarSet("usehook", ctf_hook && ctf_hook->value ? "1" : "0");
        // Zero, because `laserhook` is not about the cable.
        //
        // botlib.h: `laserhook` is be_ai_move.c's, "0 = CTF hook, 1 = laser
        // hook" -- a MOVEMENT model, telling the brain whether the hook grabs
        // instantly or has to fly there.  Threewave's hook is a projectile in
        // both of its renderings: the `#if 1 //def USE_GRAPPLE_CABLE` this
        // tree's `laserhook` cvar replaces chooses between TE_GRAPPLE_CABLE and
        // TE_MEDIC_CABLE_ATTACK and changes nothing else -- same
        // CTF_GRAPPLE_SPEED, same CTFGrappleTouch, same pull.  Pushing the
        // cvar through told the brain the hook was instantaneous whenever an
        // operator preferred the beam, and it would then aim and time for a
        // grapple this ruleset does not have.  1999 agrees by omission: its
        // `#ifdef ZOID` block sets `usehook` and `runes` and never `laserhook`,
        // which it sets only under TOURNEY, where the hook really is a laser.
        lib->funcs.BotLibVarSet("laserhook", "0");
        // Zero, and that is what gives CTF bots teams.
        //
        // The donor sets no `teamplay` under ctf at all -- its `#ifdef ZOID`
        // block sets `ctf`, `usehook` and `runes` and stops -- and the omission
        // is load-bearing rather than an oversight.  BotSameTeam() tests
        // `teamplay` first, and when it is set it compares the two clients'
        // whole skin strings; the `ctf` branch underneath it compares only the
        // half after the '/', which is exactly `ctf_r` against `ctf_b`.  So
        // `teamplay 1` here made a red in `male/ctf_r` and a red in
        // `female/ctf_r` enemies, and made two players who happened to share a
        // model team-mates -- the brain had no CTF teams at all.  It is the
        // opposite of arena's answer for the same question and for the
        // stated reason: under arena the skin is a synthetic team id and a
        // whole-string compare is what is wanted, under ctf the skin's own
        // second half already IS the team.
        lib->funcs.BotLibVarSet("teamplay", "0");
        // CTFSetupTechSpawn gates the techs on DF_CTF_NO_TECH alone, so that
        // dmflag -- not the `runes` modifier -- is what the brain must be told
        // about.  And it is told through `runes`: the brain's one read of its
        // tech switch is LibVar("runes", "0") (be_ai2_dmq2.c
        // BotSetupDeathmatchAI), and `techs` is a name only botlib.h's table
        // documents.  The 1999 `#ifdef ZOID` block sets `runes` 1 under ctf
        // for the same reason.  With it the brain drops the tech it holds to
        // take a different one it touches; with `runes` 0 it never did.
        {
            bool techs = !((int)dmflags->value & DF_CTF_NO_TECH);

            lib->funcs.BotLibVarSet("runes", techs ? "1" : "0");
            lib->funcs.BotLibVarSet("techs", techs ? "1" : "0");
        }
        break;
    case RULESET_ARENA:
        // The other side of the seam.  Not `MOD_HOOK`, which is the
        // Gladiator SDK's own `hook` cvar and knows nothing about this ruleset:
        // Rocket Arena's grapple switch is arena.cfg's `grapple:` key, which is
        // what give_ammo() hands the item out on and what RA_HookThink() fires
        // it on.  Told from the wrong switch the brain was reliably wrong in
        // both directions -- `hook 0` is the default, so a `grapple: 1` server
        // had bots that never used one, and setting `hook 1` on the shipped
        // config told them to use a grapple they are not given.
        lib->funcs.BotLibVarSet("usehook", allow_grapple ? "1" : "0");
        lib->funcs.BotLibVarSet("laserhook", "0");
        // Arena is always teamplay to the brain, because RA2 is
        // always played in teams -- a 1v1 arena is two teams of one.  This is
        // the switch that makes BotSameTeam() consult the skin at all, and the
        // synthetic skin BotLib_BotClientSettings pushes is what it consults;
        // without the pair the brain has no teams and shoots its own side.
        //
        // It is not the OSP four's answer and the difference is the skin.
        // The OSP four set theirs from RULESET_TDM alone, and why: on real
        // skins, teamplay 1 in a duel gives both duellists an imaginary
        // team-mate the moment they wear the same one.  Here the skin is the
        // team, so a lone player's team has exactly one member and the
        // comparison cannot go wrong in either direction.
        lib->funcs.BotLibVarSet("teamplay", "1");
        lib->funcs.BotLibVarSet("runes", "0");
        lib->funcs.BotLibVarSet("techs", "0");
        break;
    default:
        // Only `sp` reaches this now, and G_BotsAllowed() is false there, so no
        // library exists to be told anything.  Kept as the safe answer for a
        // ruleset added later rather than deleted: an unset libvar is whatever
        // the previous map left in the brain.
        lib->funcs.BotLibVarSet("usehook", G_ModifierEnabled(MOD_HOOK) ? "1" : "0");
        lib->funcs.BotLibVarSet("laserhook", "0");
        lib->funcs.BotLibVarSet("teamplay", G_TeamplayEnabled() ? "1" : "0");
        lib->funcs.BotLibVarSet("runes", "0");
        lib->funcs.BotLibVarSet("techs", "0");
        break;
    }
}

static int BotInitLibrary(bot_library_t *lib)
{
    int err;
    cvar_t *cvar;
    char buf[144];

    //set the maxclients and maxentities library variables before calling BotSetupLibrary
    // Game.maxclients, not maxclients->value -- the cvar is what was
    // asked for and game.maxclients is what was allocated.
    lib->funcs.BotLibVarSet("maxclients", va("%d", game.maxclients));
    lib->funcs.BotLibVarSet("maxentities", va("%d", game.maxentities));
    //maximum number of aas links
    cvar = gi.cvar("max_aaslinks", "", 0);
    if (cvar && cvar->value > 0) lib->funcs.BotLibVarSet("max_aaslinks", cvar->string);
    //maximum number of bsp links
    cvar = gi.cvar("max_bsplinks", "", 0);
    if (cvar && cvar->value > 0) lib->funcs.BotLibVarSet("max_bsplinks", cvar->string);
    //maximum number of items in a level
    cvar = gi.cvar("max_levelitems", "", 0);
    if (cvar && cvar->value > 0) lib->funcs.BotLibVarSet("max_levelitems", cvar->string);
    //automatically launch WinBSPC if AAS file not available
    BotSetVarIfSet(lib, "autolaunchbspc", "1");
    //deathmatch flags
    lib->funcs.BotLibVarSet("dmflags", dmflags->string);
    Q_snprintf(buf, sizeof(buf), "DMFLAGS %s", dmflags->string);
    lib->funcs.BotDefine(buf);

    // ---- the ruleset's own libvars ------------------------------
    //
    // The donor fenced these five with #ifdef ZOID / CH / ROCKETARENA / XATRIX
    // / ROGUE, which is one build per ruleset.  One library serves five, so the
    // fences become a runtime branch.  No libvar is invented and none is
    // dropped: every name below is in the contract's fixed set
    // and every one is pushed on every ruleset, so the brain always sees the
    // same 32 names and only their values move.
    lib->funcs.BotLibVarSet("ctf", G_Ruleset() == RULESET_CTF ? "1" : "0");
    lib->funcs.BotLibVarSet("ra", G_Ruleset() == RULESET_ARENA ? "1" : "0");
    // N7: Colored Hitman is out of scope, and the brain still reads the libvar.
    lib->funcs.BotLibVarSet("ch", "0");
    lib->funcs.BotLibVarSet("xatrix", G_LayerEnabled(LAYER_XATRIX) ? "1" : "0");
    lib->funcs.BotLibVarSet("rogue", G_LayerEnabled(LAYER_ROGUE) ? "1" : "0");
    lib->funcs.BotLibVarSet("assimilation", "0");
    lib->funcs.BotLibVarSet("teamplay_shell", "0");

    //log file.  The donor's port changed the default from 1 to 0 and
    //that is policy rather than correctness -- adopted deliberately, because a
    //public server should not write an AI trace by default.
    cvar = gi.cvar("log", "0", 0);
    lib->funcs.BotLibVarSet("log", cvar->string);
    //no chatting
    BotSetVarIfSet(lib, "nochat", "1");
    //fast chatting.  The donor pushes "0" when the cvar is SET, and 1.22 first
    //carried that with a comment rationalising it as "the switch turns the WAIT
    //off".  It does not: the brain reads `if (fastchat->value == 0.0f)` and only
    //THEN applies the random gate that decides whether a bot says anything, so
    //fastchat != 0 means "always chat".  Pushing "0" leaves the gate on, which
    //makes `fastchat 1` on the server unable to do the one thing it is named
    //for -- and every neighbour in this block pushes "1".  It is a donor typo,
    //not a subtlety, and it is what made the chat half unobservable.
    BotSetVarIfSet(lib, "fastchat", "1");
    //alternative names
    BotSetVarIfSet(lib, "altnames", "1");
    //rocket jumping, as the cvar says.  The donor pushed only a "1", and the
    //brain's own default is LibVar("rocketjump", "1") -- so `rocketjump 0`
    //could never reach it and the bots rocket-jumped regardless.  The same slip
    //as fastchat's above, the other way round.
    cvar = gi.cvar("rocketjump", "1", 0);
    lib->funcs.BotLibVarSet("rocketjump", cvar->string);
    //forced clustering calculations
    BotSetVarIfSet(lib, "forceclustering", "1");
    //forced reachability calculations
    BotSetVarIfSet(lib, "forcereachability", "1");
    //force writing of AAS to file
    BotSetVarIfSet(lib, "forcewrite", "1");
    //no AAS optimization
    BotSetVarIfSet(lib, "nooptimize", "1");
    //number of reachabilities to calculate each frame
    cvar = gi.cvar("framereachability", "20", 0);
    lib->funcs.BotLibVarSet("framereachability", cvar->string);
    //base, game and cd directory
    BotSetPathVars(lib);
    //...and the botlib's own data directory under the gamedir, where it has one
    //(R-BOT-31).  Only the Quake III botlib reads `datadir`: with it set, every
    //file it opens -- its botfiles, its AAS files -- comes from there and from
    //nowhere else, so it can never be handed Gladiator's, which have the same
    //names in another format.  Gladiator's files are where 1999 put them.
    if (lib->botlib && lib->botlib->datadir[0])
        lib->funcs.BotLibVarSet("datadir", (char *)lib->botlib->datadir);

    BotRulesetLibVars(lib);

    //setup the bot library
    err = lib->funcs.BotSetupLibrary();
    if (err != BLERR_NOERROR) return false;
    //load the map
    err = lib->funcs.BotLoadMap(level.mapname,
                                bot_max_modelindexes, modelindexes,
                                bot_max_soundindexes, soundindexes,
                                bot_max_imageindexes, imageindexes);
    if (err != BLERR_NOERROR)
    {
        //remembered for the level, per botlib: see CheckMinimumPlayers
        BotlibSetMapFailed(lib->botlib);
        return false;
    } //end if
    return true;
} //end of the function BotInitLibrary
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotCloseLibrary(void *handle)
{
#if defined(_WIN32)
    FreeLibrary(handle);
#else
    dlclose(handle);
#endif
} //end of the function BotCloseLibrary

static void BotUnloadLibrary(bot_library_t *lib)
{
    //unlink library from list
    if (lib->prev) lib->prev->next = lib->next;
    else botglobals.firstbotlib = lib->next;
    if (lib->next) lib->next->prev = lib->prev;
    //shut down the library
    lib->funcs.BotShutdownLibrary();
    //free the bot library
    BotCloseLibrary(lib->handle);
    //free the memory of the library structure
    gi.TagFree(lib);
} //end of the function BotUnloadLibrary
//===========================================================================
// The 1999 binaries are not a target.  The brain is compiled from
// gladiator-bot-restored/botlib for whichever platform the game was built for,
// so the default name follows the same CPUSTRING/SHLIBEXT convention the engine
// uses for the game library itself rather than the 1999 "gladi386.so".
//===========================================================================
const char *BotDefaultLibrary(void)
{
    // The 1999 defaults were `gladiator.dll` and `gladi386.so`, and the second
    // is a name for a 32-bit x86 object, which is not a target here,
    // because gladiator-bot-restored compiles the brain for whichever platform
    // the game was built for.  The name it produces is `gladiator.so`, so that
    // is the default and the CPU does not appear in it: one gamedir holds one
    // brain, the loader reports the bitness of both sides when they disagree,
    // and `botlib` overrides the name for anyone who wants two.
#if defined(_WIN32)
    return "gladiator.dll";
#else
    return "gladiator.so";
#endif
}
//===========================================================================
// bot library loading
//
// NOTE: this is platform dependent code
//===========================================================================
typedef bot_export_t *(*PFNGetBotAPI)(bot_import_t *import);

// Opens a library file, and says why when it will not open.
static void *BotOpenLibrary(const char *botlibdir)
{
    void *botlibhandle;

#if defined(_WIN32)
    botlibhandle = LoadLibraryA(botlibdir);
    if (!botlibhandle)
    {
        // Report the reason and the bitness of both sides, and refuse
        // the bot rather than killing the server.  A mismatched brain is the
        // failure this message exists for, and "couldn't load" alone does not
        // say which of the two is 32-bit.  The ELF loader's own text names the
        // brain's class (dlerror, below); Windows gives only a number, and the
        // number a DLL of the other word size gets is ERROR_BAD_EXE_FORMAT.
        DWORD err = GetLastError();

        if (err == ERROR_BAD_EXE_FORMAT)
            gi.dprintf("couldn't load %s: error %lu, not a %d-bit DLL (game is "
                       "%d-bit; a brain of the other word size cannot be "
                       "loaded)\n", botlibdir, (unsigned long)err,
                       (int)(sizeof(void *) * 8), (int)(sizeof(void *) * 8));
        else
            gi.dprintf("couldn't load %s: error %lu (game is %d-bit)\n",
                       botlibdir, (unsigned long)err, (int)(sizeof(void *) * 8));
        return NULL;
    } //end if
#else
    botlibhandle = dlopen(botlibdir, RTLD_NOW);
    if (!botlibhandle)
    {
        gi.dprintf("couldn't load %s: %s (game is %d-bit; a brain of the other "
                   "word size cannot be loaded)\n",
                   botlibdir, dlerror(), (int)(sizeof(void *) * 8));
        return NULL;
    } //end if
#endif
    return botlibhandle;
} //end of the function BotOpenLibrary

static PFNGetBotAPI BotLibraryEntry(void *botlibhandle, const char *botlibdir)
{
    PFNGetBotAPI GetBotAPI;

#if defined(_WIN32)
    GetBotAPI = (PFNGetBotAPI)(void *)GetProcAddress(botlibhandle, "GetBotAPI");
    if (!GetBotAPI)
        gi.dprintf("couldn't find GetBotAPI in %s\n", botlibdir);
#else
    dlerror();
    GetBotAPI = (PFNGetBotAPI)dlsym(botlibhandle, "GetBotAPI");
    if (!GetBotAPI)
        gi.dprintf("couldn't find GetBotAPI in %s: %s\n", botlibdir, dlerror());
#endif
    return GetBotAPI;
} //end of the function BotLibraryEntry

//===========================================================================
// The library already loaded from the same FILE, whatever name reached it.
//
// The loader hands back the object it already has when the same file is opened
// a second time -- under another path, through a link, by a relative name --
// so two entries here could be one image with one set of globals: one AAS
// world, one botlib setup, and a second BotSetupLibrary on top of the first.
// That is the case the 1999 refusal of a second library actually protected
// (R-BOT-33), and the handle is what says it, where the path cannot.
//===========================================================================
static bot_library_t *BotLibraryWithHandle(void *handle)
{
    bot_library_t *lib;

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        if (lib->handle == handle) return lib;
    } //end for
    return NULL;
} //end of the function BotLibraryWithHandle

bot_library_t *BotlibLoaded(const botlib_t *botlib)
{
    bot_library_t *lib;

    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        if (lib->botlib == botlib) return lib;
    } //end for
    return NULL;
} //end of the function BotlibLoaded

//===========================================================================
// The handshake (R-BOT-31).  `BotVersion` is slot 0 of the export table and it
// is how a library says which botlib it is: "BotLib v0.96" for Gladiator's --
// the reconstruction and the 1999 binary alike -- and "Q3Backport-<n>" for the
// Quake III botlib.  A library that answers neither is refused: the data half
// of the contract -- its inventory numbering, its HUD stats, where its files
// are -- is per botlib, and a botlib this game does not know has none it could
// be given.
//===========================================================================
static const botlib_t *BotHandshake(bot_export_t *exports, const char *botlibdir)
{
    const char *version = exports->BotVersion ? exports->BotVersion() : NULL;
    const botlib_t *botlib = BotlibForVersion(version);

    if (!botlib)
        gi.dprintf("%s reports BotVersion \"%s\", which is no botlib this game "
                   "knows (gladiator answers \"%s...\", q3 \"%s...\")\n",
                   botlibdir, version ? version : "",
                   botlibs[BOTLIB_GLADIATOR].version, botlibs[BOTLIB_Q3].version);
    return botlib;
} //end of the function BotHandshake

static bot_library_t *BotLoadLibrary(const char *botlibdir, const botlib_t *want)
{
    bot_library_t *lib;
    PFNGetBotAPI GetBotAPI;
    void *botlibhandle;
    bot_export_t *exports;
    const botlib_t *botlib;

    botlibhandle = BotOpenLibrary(botlibdir);
    if (!botlibhandle) return NULL;
    lib = BotLibraryWithHandle(botlibhandle);
    if (lib)
    {
        //the loader counted a second reference to the image; give it back
        BotCloseLibrary(botlibhandle);
        if (lib->botlib == want) return lib;
        gi.dprintf("%s is already loaded as %s, which is the %s botlib and not "
                   "the %s botlib\n", botlibdir, lib->path, lib->botlib->id,
                   want->id);
        return NULL;
    } //end if
    GetBotAPI = BotLibraryEntry(botlibhandle, botlibdir);
    if (!GetBotAPI)
    {
        BotCloseLibrary(botlibhandle);
        return NULL;
    } //end if
    exports = GetBotAPI(&botglobals.gamebotimport);
    if (!exports)
    {
        gi.dprintf("GetBotAPI in %s returned nothing\n", botlibdir);
        BotCloseLibrary(botlibhandle);
        return NULL;
    } //end if
    botlib = BotHandshake(exports, botlibdir);
    if (botlib != want)
    {
        if (botlib)
            gi.dprintf("%s is the %s botlib (\"%s\"), not the %s "
                       "botlib\n", botlibdir, botlib->id, exports->BotVersion(),
                       want->id);
        BotCloseLibrary(botlibhandle);
        return NULL;
    } //end if

    lib = gi.TagMalloc(sizeof(bot_library_t), TAG_GAME);
    memset(lib, 0, sizeof(bot_library_t));
    Q_strlcpy(lib->path, botlibdir, sizeof(lib->path));
    lib->handle = botlibhandle;
    lib->botlib = botlib;
    //Gladiator's twenty slots.  A botlib's table may be longer -- the Quake III
    //botlib appends its own after Test -- and the rest is not this game's to read.
    lib->funcs = *exports;
    //what the brain has to find in the index tables when BotInitLibrary hands
    //it the map, and the game does not register for it (BotPrecache).  Before
    //the library is on the list: a registration made with one on it is relayed
    //to it at once, and this one has not been set up yet.
    BotPrecache();
    BotInitMuzzleFlashToSoundindex();
    //add the library to the list
    lib->next = botglobals.firstbotlib;
    lib->prev = NULL;
    if (botglobals.firstbotlib) botglobals.firstbotlib->prev = lib;
    botglobals.firstbotlib = lib;
    //initialize library
    if (!BotInitLibrary(lib))
    {
        BotUnloadLibrary(lib);
        return NULL;
    } //end if
    //
    gi.dprintf("loaded %s (%s), the %s botlib\n", botlibdir,
               lib->funcs.BotVersion ? lib->funcs.BotVersion() : "no version",
               botlib->id);
    // A Test() round trip at load, which is the only check either side has
    // that the by-value bsp_trace_t and the pointer-bearing tables agree.
    // botglobals.notest turns it off for a brain that has none.
    if (!botglobals.notest && lib->funcs.Test)
    {
        vec3_t a = { 1, 2, 3 }, b = { 4, 5, 6 };
        lib->funcs.Test(0, "colosseum", a, b);
    } //end if
    return lib;
} //end of the function BotLoadLibrary
//===========================================================================
// Which botlib a library file is, without setting it up: `botlib`'s question
// (BotLibraryOverride).  Opened, asked its BotVersion and closed again, so
// the image -- and whatever its GetBotAPI wrote into its own globals -- goes
// with it.  What does not go is what it allocated through this game's
// GetMemory: the Quake III botlib's GetBotAPI seeds eighteen libvars there,
// about two kilobytes of TAG_GAME that stay until the game ends, and it cannot
// be shut down to free them because it was never set up.  Asked once per value
// of `botlib`, so that is bounded.  A file that is already loaded is asked
// nothing: its GetBotAPI would reset a botlib that is running.
//===========================================================================
static const botlib_t *BotLibraryIdentify(const char *botlibdir)
{
    PFNGetBotAPI GetBotAPI;
    bot_export_t *exports;
    const botlib_t *botlib;
    bot_library_t *lib;
    void *handle;

    handle = BotOpenLibrary(botlibdir);
    if (!handle) return NULL;
    lib = BotLibraryWithHandle(handle);
    if (lib)
    {
        BotCloseLibrary(handle);
        return lib->botlib;
    } //end if
    GetBotAPI = BotLibraryEntry(handle, botlibdir);
    exports = GetBotAPI ? GetBotAPI(&botglobals.gamebotimport) : NULL;
    botlib = exports ? BotHandshake(exports, botlibdir) : NULL;
    BotCloseLibrary(handle);
    return botlib;
} //end of the function BotLibraryIdentify
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotUnloadAllLibraries(void)
{
    bot_library_t *lib;

    for (lib = botglobals.firstbotlib; lib; lib = botglobals.firstbotlib)
    {
        BotUnloadLibrary(lib);
    } //end for
} //end of the function BotUnloadAllLibraries
//===========================================================================
// Where a bare library name is looked for, in order: beside the game library,
// where the engine looked for THAT -- q2pro loads game<cpu> from `homedir`
// and then from `libdir`, each with the gamedir under it -- and then basedir
// + gamedir, the 1999 search.  The first that holds the file wins; when none
// does, the 1999 path is what dlopen is handed, so its failure names the
// place the documentation does.  basedir alone could not find a brain
// installed beside the game library on a system install, which keeps the
// libraries under libdir and the data under basedir, nor under a homedir.
//===========================================================================
static void BotLibrarySearch(char *out, int size, const char *name)
{
    const char *roots[3];
    FILE *fp;
    int i;

    roots[0] = gi.cvar("homedir", "", 0)->string;
    roots[1] = gi.cvar("libdir", "", 0)->string;
    roots[2] = G_FsBaseDir();
    for (i = 0; i < 3; i++)
    {
        if (!roots[i][0]) continue;
        Q_strlcpy(out, roots[i], size);
        AppendPathSeperator(out, size);
        Q_strlcat(out, G_FsGameDir(), size);
        AppendPathSeperator(out, size);
        Q_strlcat(out, name, size);
        //the 1999 root is the answer whether the file is there or not
        if (i == 2) return;
        fp = fopen(out, "rb");
        if (fp)
        {
            fclose(fp);
            return;
        } //end if
    } //end for
} //end of the function BotLibrarySearch
//===========================================================================
// A library name, as an OS path.
//
// A path is used as given, and a bare name is searched for (BotLibrarySearch:
// homedir, libdir, then basedir, each with the gamedir under it).  The donor
// decides between them with `access(path, 4)`, and the obvious modernisation
// -- ask the engine's filesystem whether it can read the file -- is wrong and
// was wrong in the first run of tools/botmatrix.sh: the engine finds
// `gladiator.so` in the gamedir and answers yes, so the bare name went to
// dlopen, which searches the LINKER's paths and not the gamedir, and every bot
// failed to load with "cannot open shared object file".  dlopen needs an OS
// path, so the question is not "can this be read" but "is this already a
// path" -- which is what a separator says.
//===========================================================================
static void BotLibraryResolve(const char *name, char *out, int size)
{
    if (!strchr(name, '/') && !strchr(name, '\\'))
        BotLibrarySearch(out, size, name);
    else
        Q_strlcpy(out, name, size);
} //end of the function BotLibraryResolve

bool BotLibraryExists(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (!f) return false;
    fclose(f);
    return true;
} //end of the function BotLibraryExists
//===========================================================================
// `botlib`, with two botlibs (R-BOT-32).
//
// It names the file a bot library is loaded from, as it always has -- and a
// file is one botlib's or the other's, which its own BotVersion says.  So it is
// asked once, per value: a `botlib` that answers as the Quake III botlib is that
// botlib's library, one that answers as Gladiator's is Gladiator's, and the
// other botlib loads its own name.  It does not choose which botlib bots are
// driven by -- `botlibs` does that -- and at its default, BotDefaultLibrary(),
// it overrides nothing.
//===========================================================================
static const botlib_t *BotLibraryOverride(void)
{
    static char asked[BOT_MAX_PATH];
    static const botlib_t *answer;
    cvar_t *botlib = gi.cvar("botlib", BotDefaultLibrary(), 0);
    char path[BOT_MAX_PATH];

    if (!botlib->string[0] || !Q_stricmp(botlib->string, BotDefaultLibrary()))
        return NULL;
    if (strcmp(asked, botlib->string))
    {
        Q_strlcpy(asked, botlib->string, sizeof(asked));
        BotLibraryResolve(botlib->string, path, sizeof(path));
        answer = BotLibraryIdentify(path);
        if (answer)
            gi.dprintf("botlib \"%s\" is the %s botlib\n",
                       botlib->string, answer->id);
        else
            gi.dprintf("botlib \"%s\" is no bot library this game knows; each "
                       "botlib loads its own file\n", botlib->string);
    } //end if
    return answer;
} //end of the function BotLibraryOverride

void BotlibPath(const botlib_t *botlib, char *out, int size)
{
    if (BotLibraryOverride() == botlib)
        BotLibraryResolve(gi.cvar("botlib", BotDefaultLibrary(), 0)->string,
                          out, size);
    else
        BotLibraryResolve(BotlibFile(botlib), out, size);
} //end of the function BotlibPath
//===========================================================================
// The library a bot of `botlib` runs on: the one already loaded for that botlib,
// else its file, loaded now.
//
// The donor refuses a second library outright -- `if (firstbotlib) return
// NULL` -- and this tree kept that, on the reasoning that one process cannot
// hold two AAS worlds.  That is true of ONE botlib loaded twice, which is the
// same image and the same globals (BotLibraryWithHandle), and false of two
// botlibs: each library is its own image with its own AAS world, and both are
// opened without RTLD_GLOBAL -- as q2pro opens this library -- so the names
// they share bind each to its own.  So the rule is one library PER BOTLIB, and
// a server whose `botlibs` offers both runs both at once, each bot on its own
// botlib (R-BOT-33).  The 1999 game's data structures were already built for
// it: a library per bot, and every call that is not one bot's going to every
// library on the list.
//===========================================================================
bot_library_t *BotUseBotlib(const botlib_t *botlib)
{
    char botlibdir[BOT_MAX_PATH] = "";
    bot_library_t *lib;

    if (!botlib) return NULL;
    lib = BotlibLoaded(botlib);
    if (lib)
    {
        lib->users++;
        return lib;
    } //end if
    BotlibPath(botlib, botlibdir, sizeof(botlibdir));
    lib = BotLoadLibrary(botlibdir, botlib);
    if (lib) lib->users++;
    return lib;
} //end of the function BotUseBotlib
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotFreeLibrary(bot_library_t *lib)
{
    cvar_t *freebotlib;

    if (!lib) return;
    lib->users--;
    if (lib->users <= 0)
    {
        freebotlib = gi.cvar("freebotlib", "1", 0);
        if (freebotlib->value) BotUnloadLibrary(lib);
    } //end if
} //end of the function BotFreeLibrary
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotLibraryDump(void)
{
    bot_library_t *lib;
    bot_state_t *bs;
    edict_t *ent;
    int i;

    gi.dprintf("Library Dump:\n");
    if (!botglobals.firstbotlib)
    {
        gi.dprintf("no libraries found\n");
        return;
    } //end if
    for (lib = botglobals.firstbotlib; lib; lib = lib->next)
    {
        gi.dprintf("-------------------------------------\n");
        gi.dprintf("%s (%d user%s), the %s botlib (%s)\n", lib->path, lib->users,
                   lib->users == 1 ? "" : "s", lib->botlib->id,
                   lib->funcs.BotVersion ? lib->funcs.BotVersion() : "no version");
        for (i = 0; i < game.maxclients; i++)
        {
            bs = &botglobals.botstates[i];
            if (!bs->active) continue;
            if (bs->library != lib) continue;
            ent = DF_CLIENTENT(i);
            //...and a bot's own skill, where its botlib has them -- the one
            //place outside the botlib that says what a bot was set up at
            //(R-BOT-34)
            if (lib->botlib->skills && ent->client)
                gi.dprintf("    client %3d: %s, skill %d\n", i,
                           ent->client->pers.netname,
                           BotSkillOf(ent->client->pers.userinfo));
            else
                gi.dprintf("    client %3d: %s\n", i,
                           ent->client ? ent->client->pers.netname : "?");
        } //end for
    } //end for
} //end of the function BotLibraryDump
//===========================================================================
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static const char *Ptr2PathWithMaxSize(const char *path, int size)
{
    int length;
    const char *ptr, *bestptr;

    bestptr = path;
    length = strlen(bestptr);
    if (length > size)
    {
        ptr = &bestptr[length - 1];
        bestptr = NULL;
        for (length = 0; length < size; length++)
        {
            if (*ptr == '\\' || *ptr == '/') bestptr = ptr;
            ptr--;
        } //end for
        if (!bestptr) bestptr = ptr;
    } //end if
    return bestptr;
} //end of the function Ptr2PathWithMaxSize
//===========================================================================
// `sv clientdump` -- read to prove no client slot leaked.
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotClientDump(void)
{
    edict_t *ent;
    int i;
    const char *path;

    for (i = 0; i < game.maxclients; i++)
    {
        ent = DF_CLIENTENT(i);
        if (!ent->inuse)
        {
            gi.dprintf("%3d: -\n", i);
        } //end if
        else if (ent->flags & FL_BOT)
        {
            gi.dprintf("%3d: %-16s ", i, ent->client->pers.netname);
            // The donor indexes botstates[i].library unguarded, which is a
            // null dereference for a client that carries FL_BOT with no
            // library -- exactly the state BotDestroy passes through.
            if (!botglobals.botstates[i].library)
            {
                gi.dprintf("(no library)\n");
                continue;
            } //end if
            path = botglobals.botstates[i].library->path;
            if (strlen(path) > 25)
            {
                //minus three for the dots
                path = Ptr2PathWithMaxSize(path, 25 - 3);
                gi.dprintf("...");
            } //end if
            gi.dprintf("%s\n", path);
        } //end if
        else
        {
            gi.dprintf("%3d: %-16s human\n", i, ent->client->pers.netname);
        } //end else
    } //end for
    gi.dprintf("%d bot%s, %d client slot%s\n", botglobals.numbots,
               botglobals.numbots == 1 ? "" : "s",
               game.maxclients, game.maxclients == 1 ? "" : "s");
} //end of the function BotClientDump
//===========================================================================
// setup the bot library import functions
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
static void BotSetupBotLibImport(void)
{
    bot_import_t gamebotimport;

    memset(&gamebotimport, 0, sizeof(gamebotimport));
    gamebotimport.BotInput = BotLibImport_BotInput;
    gamebotimport.BotClientCommand = BotClientCommand;      //bl_redirgi.c
    gamebotimport.Print = BotLibImport_Print;
    gamebotimport.Trace = BotLibImport_Trace;
    gamebotimport.PointContents = gi.pointcontents;
    gamebotimport.GetMemory = BotLibImport_GetMemory;
    gamebotimport.FreeMemory = BotLibImport_FreeMemory;
    //debug lines
    gamebotimport.DebugLineCreate = DebugLineCreate;        //bl_debug.c
    gamebotimport.DebugLineDelete = DebugLineDelete;        //bl_debug.c
    gamebotimport.DebugLineShow = DebugLineShow;            //bl_debug.c
    //
    botglobals.gamebotimport = gamebotimport;
} //end of the function BotSetupBotLibImport
//===========================================================================
// initialize bot globals and allocate bot states
//
// Parameter:               -
// Returns:                 -
// Changes Globals:     -
//===========================================================================
void BotSetup(void)
{
    static bool announced;

    //allocate memory for the bot states
    botglobals.botstates = gi.TagMalloc(game.maxclients * sizeof(bot_state_t), TAG_GAME);
    memset(botglobals.botstates, 0, game.maxclients * sizeof(bot_state_t));
    //allocate memory for the bot input
    botglobals.botinputs = gi.TagMalloc(game.maxclients * sizeof(bot_input_t), TAG_GAME);
    memset(botglobals.botinputs, 0, game.maxclients * sizeof(bot_input_t));
    //allocate memory for the array with new input flags
    botglobals.botnewinput = gi.TagMalloc(game.maxclients * sizeof(bool), TAG_GAME);
    memset(botglobals.botnewinput, 0, game.maxclients * sizeof(bool));
    //number of bots currently in the game
    botglobals.numbots = 0;
    //setup the bot library import structure
    BotSetupBotLibImport();
    //The index tables, now that game.csr is chosen
    BotIndexesAlloc();
    //Pick the debug-line implementation and say which one
    BotDebugInit();

    // FRAMETIME is 0.1 s and Colosseum does not advertise GMF_VARIABLE_FPS.
    // If the engine is running at another rate the bots' think time and the
    // brain's physics libvars disagree, so say so once.
    //
    // "Once" is now load-bearing: ReadGame calls BotSetup again after its
    // FreeTags(TAG_GAME), so this runs twice per savegame load and the warning
    // is about the server, not about the call.
    if (!announced && gi.cvar("sv_fps", "10", 0)->value != 1.0f / FRAMETIME)
    {
        gi.dprintf("Colosseum: sv_fps is %s and the bot layer assumes %.0f "
                   "; bot movement will be wrong\n",
                   gi.cvar("sv_fps", "10", 0)->string, 1.0f / FRAMETIME);
    } //end if
    announced = true;
} //end of the function BotSetup
//===========================================================================
// ShutdownGame calls BotUnloadAllLibraries here; the bots themselves go first,
// so that the brain sees a shutdown per client before its library is closed
// rather than being unmapped underneath them.
//===========================================================================
void BotShutdown(void)
{
    BotDestroyAll();
    BotUnloadAllLibraries();
    bot_MenuDestroy();
    memset(&botglobals, 0, sizeof(botglobals));
    BotIndexesForget();
}
//===========================================================================
// Every TAG_GAME allocation this layer owns has just been freed by somebody
// else -- ReadGame opens with gi.FreeTags(TAG_GAME) -- so drop the pointers
// without freeing them.  Five owners, and they were found one crash at a time:
// the index tables (SpawnEntities precached into freed memory and
// BotInitMuzzleFlashToSoundindex read a string pointer out of it) and the menu
// tree (bot_MenuDestroy walked it at ShutdownGame).  The roster and the queue
// are here because gi.TagFree is how LoadBots and the queue drain release them,
// which after a FreeTags is a double free rather than a crash -- the quiet one.
//
// This is the counterpart of BotSetup and the two are called as a pair.
//===========================================================================
void BotForgetGameMemory(void)
{
    memset(&botglobals, 0, sizeof(botglobals));
    BotIndexesForget();
    BotListForget();
    BotQueueForget();
    bot_MenuForget();
}
//===========================================================================
// The frame order, in one place.
//
//   1. AddQueuedBots()
//   2. BotStartFrame(level.time)
//   3. the entity loop            -- G_RunFrame's, before this is called
//   4. BotUpdateEntity() for every inuse edict without SVF_NOCLIENT
//   5. per bot, in slot order: BotUpdateClient -> BotAI -> BotExecuteInput
//   6. CheckMinimumPlayers()
//   7. CheckDMRules()             -- G_RunFrame's, after this returns
//
// Steps 4 and 5 must not interleave: the brain is entitled to a complete world
// snapshot before any bot thinks.  Two loops, and this comment, are why.
//===========================================================================
//===========================================================================
// "with 32 bots on a loaded map the bot section of G_RunFrame stays under half
// a 100 ms frame on the reference machine, or the shortfall is reported".  A
// requirement with a number in it needs a measurement, and the measurement has
// to come from inside the library: nothing outside it can tell the bot section
// apart from the rest of the frame.  CLOCK_MONOTONIC because the number is a
// duration.
//===========================================================================
static struct {
    int64_t frames;         // frames in which the bot section ran at all
    int64_t total_us;       // ...and what they cost
    int64_t worst_us;
    int     worst_bots;
    int     worst_edicts;
} botperf;

//
// Microseconds off a monotonic clock, or 0 if there is not one.  Two
// implementations because there are two: MinGW does not put `clock_gettime` in
// the default link set -- it lives in libwinpthread -- and a game DLL that
// drags in a threading runtime to time itself is the wrong trade.  The build
// matrix is what found this: it links clean on five ELF targets and fails on
// both PE ones, which is exactly the class of defect ten configurations exist
// to catch.
//
static int64_t BotPerfNow(void)
{
#if defined(_WIN32)
    LARGE_INTEGER freq, now;

    if (!QueryPerformanceFrequency(&freq) || !freq.QuadPart)
        return 0;
    if (!QueryPerformanceCounter(&now))
        return 0;
    return (int64_t)(now.QuadPart / (freq.QuadPart / 1000000));
#else
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts))
        return 0;
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
#endif
}

void BotPerfReset(void)
{
    memset(&botperf, 0, sizeof(botperf));
}

void BotPerfReport(void)
{
    newgameimport.dprintf("botperf frames %lld bots %d edicts %d mean %lld us "
                          "worst %lld us budget %d us\n",
                          (long long)botperf.frames, botglobals.numbots,
                          globals.num_edicts,
                          botperf.frames ? (long long)(botperf.total_us / botperf.frames) : 0LL,
                          (long long)botperf.worst_us,
                          BOTPERF_BUDGET_US);
    newgameimport.dprintf("botperf worst frame had %d bot(s) and %d edict(s)\n",
                          botperf.worst_bots, botperf.worst_edicts);
}

void BotRunFrame(void)
{
    int i;
    edict_t *ent;
    int64_t started;

    // Steps 4 and 5 cost a walk of every edict, so they are skipped entirely
    // when no bot exists, which keeps a bot-free server paying nothing for the
    // layer.
    if (botglobals.numbots <= 0)
        return;

    started = BotPerfNow();

    //4: the world snapshot
    ent = &g_edicts[0];
    for (i = 0; i < globals.num_edicts; i++, ent++)
    {
        if (!ent->inuse) continue;
        if (ent->svflags & SVF_NOCLIENT) continue;
        BotLib_BotUpdateEntity(ent);
    } //end for

    //5: and only then, the bots
    for (i = 0; i < game.maxclients; i++)
    {
        ent = DF_CLIENTENT(i);
        if (!ent->inuse) continue;
        if (!(ent->flags & FL_BOT)) continue;
        if (!BotStarted(ent)) continue;
        BotLib_BotUpdateClient(ent);
        BotLib_BotAI(ent, FRAMETIME);
        BotExecuteInput(ent);
    } //end for

    //the debug lines the brain asked for, re-issued if the engine's extension
    //is what is drawing them
    BotDebugFrame();

    if (started)
    {
        int64_t us = BotPerfNow() - started;

        botperf.frames++;
        botperf.total_us += us;
        if (us > botperf.worst_us)
        {
            botperf.worst_us = us;
            botperf.worst_bots = botglobals.numbots;
            botperf.worst_edicts = globals.num_edicts;
        } //end if
    } //end if
} //end of the function BotRunFrame
//===========================================================================
// `sv botstats` (R-BOT-36): a per-client record of one measurement window, so
// that a match between two botlibs' bots can be scored from outside the
// library.  `sv botperf` measures what the bots cost; this measures what they
// did.
//
// Counted at the three points the game already funnels every event through,
// and nowhere else: T_Damage past the protections and the team rules (the
// same point BotClientHurt and tourney's accuracy table read, so `take` is
// what the hit actually cost after armour), player_die once per death, and
// Touch_Item once per pickup that was taken.  A slot's counters are the
// slot's, not the person's: a window is meant to be taken with the same
// clients from reset to report, and a reader that cannot promise that should
// compare `sv clientdump` at both ends.
//
// Each death also prints one `botstats kill` line while the window is open,
// because a kill matrix -- who killed whom, and with what -- is the measure a
// comparison actually needs, and a per-slot total cannot be taken apart into
// one afterwards.  The lines are console-only and appear only after an
// explicit `sv botstats reset`, so a server that never asks prints nothing.
//===========================================================================
enum {
    BOTSTATS_WEAPON,
    BOTSTATS_AMMO,
    BOTSTATS_ARMOR,
    BOTSTATS_HEALTH,
    BOTSTATS_POWERUP,
    BOTSTATS_OTHER,
    BOTSTATS_PICKUPS
};

static struct {
    bool open;
    int  since;                 // level.framenum of the reset
    struct {
        int kills;              // other clients killed, team-mates excluded
        int deaths;             // every death, however caused
        int suicides;           // killed by themselves or by the world
        int teamkills;          // team-mates killed
        int dmg_given;          // to other clients, team-mates excluded
        int dmg_taken;          // from other clients, team-mates excluded
        int dmg_self;           // to themselves
        int dmg_team;           // to team-mates
        int hits;               // hits that cost another client something
        int pickups[BOTSTATS_PICKUPS];
    } cl[MAX_CLIENTS];
} botstats;

//
// The team a client is on in the running ruleset's own terms, or -1.  Not
// OnSameTeam(), which answers only for arena and dmflags teams: ctf keeps its
// teams in `ctf_team` and the OSP pair in `team`, where 2 is "no team".
//
static int BotStatsTeam(edict_t *ent)
{
    switch (G_Ruleset())
    {
        case RULESET_CTF:
            return ent->client->resp.ctf_team == CTF_NOTEAM ? -1 : ent->client->resp.ctf_team;
        case RULESET_ARENA:
            return ent->client->resp.teamnum;
        case RULESET_TDM:
        case RULESET_DUEL:
            return ent->client->resp.team == 0 || ent->client->resp.team == 1 ?
                   ent->client->resp.team : -1;
        default:
            return -1;
    } //end switch
} //end of the function BotStatsTeam

static bool BotStatsTeamMates(edict_t *a, edict_t *b)
{
    int team = BotStatsTeam(a);

    return a != b && team >= 0 && team == BotStatsTeam(b);
} //end of the function BotStatsTeamMates

void BotStatsReset(bool open)
{
    memset(&botstats, 0, sizeof(botstats));
    botstats.open = open;
    botstats.since = level.framenum;
} //end of the function BotStatsReset

void BotStatsHurt(edict_t *targ, edict_t *attacker, int mod, int take)
{
    int t, a;

    if (!botstats.open || take <= 0 || !targ->client || !attacker || !attacker->client)
        return;
    t = DF_ENTCLIENT(targ);
    a = DF_ENTCLIENT(attacker);
    if (targ == attacker)
    {
        botstats.cl[a].dmg_self += take;
    } //end if
    else if (BotStatsTeamMates(targ, attacker))
    {
        botstats.cl[a].dmg_team += take;
    } //end else if
    else
    {
        botstats.cl[a].dmg_given += take;
        botstats.cl[a].hits++;
        botstats.cl[t].dmg_taken += take;
    } //end else
} //end of the function BotStatsHurt

void BotStatsDeath(edict_t *self, edict_t *attacker, int mod)
{
    int v, a = -1;
    const char *kind;

    if (!botstats.open || !self->client)
        return;
    v = DF_ENTCLIENT(self);
    botstats.cl[v].deaths++;
    if (attacker && attacker->client)
        a = DF_ENTCLIENT(attacker);
    if (a < 0 || attacker == self)
    {
        botstats.cl[v].suicides++;
        kind = a < 0 ? "world" : "self";
    } //end if
    else if (BotStatsTeamMates(self, attacker))
    {
        botstats.cl[a].teamkills++;
        kind = "team";
    } //end else if
    else
    {
        botstats.cl[a].kills++;
        kind = "frag";
    } //end else
    newgameimport.dprintf("botstats kill %d %d %d %d %s\n", level.framenum, a, v,
                          mod & ~MOD_FRIENDLY_FIRE, kind);
} //end of the function BotStatsDeath

//
// `health` is the caller's, because only g_items.c can see Pickup_Health and
// a health item's itemlist row has no classname to recognise it by.
//
void BotStatsPickup(edict_t *other, const gitem_t *item, bool health)
{
    int kind;

    if (!botstats.open || !other->client || !item)
        return;
    if (item->flags & IT_WEAPON)
        kind = BOTSTATS_WEAPON;
    else if (item->flags & IT_AMMO)
        kind = BOTSTATS_AMMO;
    else if (item->flags & IT_ARMOR)
        kind = BOTSTATS_ARMOR;
    else if (item->flags & IT_POWERUP)
        kind = BOTSTATS_POWERUP;
    else if (health)
        kind = BOTSTATS_HEALTH;
    else
        kind = BOTSTATS_OTHER;
    botstats.cl[DF_ENTCLIENT(other)].pickups[kind]++;
} //end of the function BotStatsPickup

//
// One header line, then one line per client in use: its botlib -- `human`
// for a person -- its skill where its botlib has one, its team, the
// ruleset's own score, and the window's counters.  The name comes last
// because it is the only field that can contain a space.
//
void BotStatsReport(void)
{
    edict_t *ent;
    const char *lib, *skill;
    int i, *p;

    newgameimport.dprintf("botstats frame %d since %d frames %d ruleset %s %s\n",
                          level.framenum, botstats.since,
                          level.framenum - botstats.since,
                          G_RulesetName(G_Ruleset()),
                          botstats.open ? "open" : "closed");
    for (i = 0; i < game.maxclients; i++)
    {
        ent = DF_CLIENTENT(i);
        if (!ent->inuse || !ent->client)
            continue;
        lib = "human";
        skill = "-";
        if (ent->flags & FL_BOT)
        {
            bot_library_t *library = botglobals.botstates ? botglobals.botstates[i].library : NULL;

            lib = library && library->botlib ? library->botlib->id : "none";
            skill = Info_ValueForKey(ent->client->pers.userinfo, "skill");
            if (!*skill)
                skill = "-";
        } //end if
        p = botstats.cl[i].pickups;
        newgameimport.dprintf("botstats client %d lib %s skill %s team %d score %d "
                              "kills %d deaths %d suicides %d teamkills %d "
                              "dmggiven %d dmgtaken %d dmgself %d dmgteam %d hits %d "
                              "weapons %d ammo %d armor %d health %d powerups %d other %d "
                              "name %s\n",
                              i, lib, skill, BotStatsTeam(ent), ent->client->resp.score,
                              botstats.cl[i].kills, botstats.cl[i].deaths,
                              botstats.cl[i].suicides, botstats.cl[i].teamkills,
                              botstats.cl[i].dmg_given, botstats.cl[i].dmg_taken,
                              botstats.cl[i].dmg_self, botstats.cl[i].dmg_team,
                              botstats.cl[i].hits,
                              p[BOTSTATS_WEAPON], p[BOTSTATS_AMMO], p[BOTSTATS_ARMOR],
                              p[BOTSTATS_HEALTH], p[BOTSTATS_POWERUP], p[BOTSTATS_OTHER],
                              ent->client->pers.netname);
    } //end for
} //end of the function BotStatsReport
