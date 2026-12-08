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
#include "g_local.h"
#include "bot/p_observer.h"
#include "bot/bl_redirgi.h"
#include "ig/ig.h" // IG: the CTF benchmark's flag events
#include "tourney/osp_hooks.h"
#include "m_player.h"

typedef enum match_s {
    MATCH_NONE,
    MATCH_SETUP,
    MATCH_PREGAME,
    MATCH_GAME,
    MATCH_POST
} match_t;

typedef enum {
    ELECT_NONE,
    ELECT_MATCH,
    ELECT_ADMIN,
    ELECT_MAP
} elect_t;

typedef struct ctfgame_s {
    int team1, team2;
    int total1, total2; // these are only set when going into intermission!
    float last_flag_capture;
    int last_capture_team;

    match_t match;      // match state
    float matchtime;    // time for match start/end (depends on state)
    int lasttime;       // last time update
    bool countdown; // has audio countdown started?

    elect_t election;   // election type
    edict_t *etarget;   // for admin election, who's being elected
    int eframe;         // etarget's resp.enterframe: the requester, not the slot
    char elevel[32];    // for map election, target level
    int evotes;         // votes so far
    int needvotes;      // votes needed
    float electtime;    // remaining time until election times out
    char emsg[256];     // election name
    int warnactive; // true if stat string 30 is active

    ghost_t ghosts[MAX_CLIENTS]; // ghost codes
} ctfgame_t;

ctfgame_t ctfgame;

cvar_t *ctf_forcejoin;

cvar_t *competition;
cvar_t *matchlock;
cvar_t *electpercentage;
cvar_t *matchtime;
cvar_t *matchsetuptime;
cvar_t *matchstarttime;
cvar_t *admin_password;
cvar_t *allow_admin;
cvar_t *warp_list;
cvar_t *warn_unbalanced;
// Ctf_hook selects the offhand hook (the 1999 default: on);
// laserhook selects the beam rendering and is what the `laserhook` libvar
// reports to the brain.
cvar_t *ctf_hook;
cvar_t *laserhook;

// Index for various CTF pics, this saves us from calling gi.imageindex
// all the time and saves a few CPU cycles since we don't have to do
// a bunch of string compares all the time.
// These are set in CTFPrecache() called from worldspawn
int imageindex_i_ctf1;
int imageindex_i_ctf2;
int imageindex_i_ctf1d;
int imageindex_i_ctf2d;
int imageindex_i_ctf1t;
int imageindex_i_ctf2t;
int imageindex_i_ctfj;
int imageindex_sbfctf1;
int imageindex_sbfctf2;
int imageindex_ctfsb1;
int imageindex_ctfsb2;

// Threewave's complete 130-item `ctf_statusbar` literal was here.  The bar is
// now emitted at runtime from the active ruleset's slot map by
// g_stats.c's sb_ctf_tail(), item for item and in this order.  A literal is
// what made slots 17/18/19 unresolvable in the first place.


static char *tnames[] = {
    "item_tech1", "item_tech2", "item_tech3", "item_tech4",
    NULL
};

// stuffcmd() moved to g_utils.c: RA2 ships a byte-identical copy and needs it
// too, and a generic engine helper should not live in one donor's file.

/*--------------------------------------------------------------------------*/

/*
=================
findradius

Returns entities that have origins within a spherical area

findradius (origin, radius)
=================
*/
static edict_t *loc_findradius(edict_t *from, vec3_t org, float rad)
{
    vec3_t  eorg;
    int     j;

    if (!from)
        from = g_edicts;
    else
        from++;
    for (; from < &g_edicts[globals.num_edicts]; from++) {
        if (!from->inuse)
            continue;
#if 0
        if (from->solid == SOLID_NOT)
            continue;
#endif
        for (j = 0; j < 3; j++)
            eorg[j] = org[j] - (from->s.origin[j] + (from->mins[j] + from->maxs[j]) * 0.5f);
        if (VectorLength(eorg) > rad)
            continue;
        return from;
    }

    return NULL;
}

static void loc_buildboxpoints(vec3_t p[8], vec3_t org, vec3_t mins, vec3_t maxs)
{
    VectorAdd(org, mins, p[0]);
    VectorCopy(p[0], p[1]);
    p[1][0] -= mins[0];
    VectorCopy(p[0], p[2]);
    p[2][1] -= mins[1];
    VectorCopy(p[0], p[3]);
    p[3][0] -= mins[0];
    p[3][1] -= mins[1];
    VectorAdd(org, maxs, p[4]);
    VectorCopy(p[4], p[5]);
    p[5][0] -= maxs[0];
    VectorCopy(p[0], p[6]);
    p[6][1] -= maxs[1];
    VectorCopy(p[0], p[7]);
    p[7][0] -= maxs[0];
    p[7][1] -= maxs[1];
}

static bool loc_CanSee(edict_t *targ, edict_t *inflictor)
{
    trace_t trace;
    vec3_t  targpoints[8];
    int i;
    vec3_t viewpoint;

// bmodels need special checking because their origin is 0,0,0
    if (targ->movetype == MOVETYPE_PUSH)
        return false; // bmodels not supported

    loc_buildboxpoints(targpoints, targ->s.origin, targ->mins, targ->maxs);

    VectorCopy(inflictor->s.origin, viewpoint);
    viewpoint[2] += inflictor->viewheight;

    for (i = 0; i < 8; i++) {
        trace = gi.trace(viewpoint, vec3_origin, vec3_origin, targpoints[i], inflictor, MASK_SOLID);
        if (trace.fraction == 1.0f)
            return true;
    }

    return false;
}

/*--------------------------------------------------------------------------*/

static const gitem_t *flag1_item;
static const gitem_t *flag2_item;

void CTFSpawn(void)
{
    if (!flag1_item)
        flag1_item = FindItemByClassname("item_flag_team1");
    if (!flag2_item)
        flag2_item = FindItemByClassname("item_flag_team2");
    memset(&ctfgame, 0, sizeof(ctfgame));

    // Everything above runs in every ruleset, so that flag1_item and flag2_item
    // are resolved for the shared drop paths -- player_die and ClientDisconnect
    // call CTFDeadDropFlag with no gate, and it indexes the inventory by
    // ITEM_INDEX(flag1_item).
    //
    // Everything below is CTF's alone.  The tech spawner is an edict with a
    // think, so leaving it ungated put a Disruptor Shield in single player and
    // one extra edict in every map -- caught by `sv ruleset`'s census reading
    // 392 where the same map had read 391.  And a server with `competition 2`
    // left in its config would have started a *deathmatch* in MATCH_SETUP,
    // where CTFMatchSetup() freezes all damage.
    if (G_Ruleset() != RULESET_CTF)
        return;

    CTFSetupTechSpawn();

    if (competition->value > 1) {
        ctfgame.match = MATCH_SETUP;
        ctfgame.matchtime = level.time + matchsetuptime->value * 60;
    }
}

void CTFInit(void)
{
    // Threewave advertises four of its cvars in SERVERINFO.  This function runs
    // for every ruleset -- CTF's flag and tech drop paths are reached from
    // shared code -- so the FLAG is ruleset-chosen while the registration is
    // not: a `dm` or `sp` server has no business publishing `capturelimit` or
    // `matchtime` to the browser, and a client reading serverinfo cannot tell a
    // cvar that exists from one that does anything.  G_InitRuleset() runs at the
    // top of InitGame, well before this, so the ruleset is resolved here.
    const int ctfinfo = (G_Ruleset() == RULESET_CTF) ? CVAR_SERVERINFO : 0;

    // `ctf` is registered and reconciled by the ruleset dispatch:
    // it is a legacy alias that can select the ruleset, and once the ruleset is
    // resolved the dispatch forces the cvar to agree.  Registering it a second
    // time here would return the same cvar and re-assert a default that
    // resolution has already decided.
    ctf_forcejoin = gi.cvar("ctf_forcejoin", "", 0);
    competition = gi.cvar("competition", "0", ctfinfo);
    matchlock = gi.cvar("matchlock", "1", ctfinfo);
    electpercentage = gi.cvar("electpercentage", "66", 0);
    matchtime = gi.cvar("matchtime", "20", ctfinfo);
    matchsetuptime = gi.cvar("matchsetuptime", "10", 0);
    matchstarttime = gi.cvar("matchstarttime", "20", 0);
    admin_password = gi.cvar("admin_password", "", 0);
    allow_admin = gi.cvar("allow_admin", "1", 0);
    warp_list = gi.cvar("warp_list", "q2ctf1 q2ctf2 q2ctf3 q2ctf4 q2ctf5", 0);
    warn_unbalanced = gi.cvar("warn_unbalanced", "1", 0);
    ctf_hook = gi.cvar("ctf_hook", "1", 0);
    laserhook = gi.cvar("laserhook", "0", 0);

    // These two are not registered by the pinned donor: port_ctf's g_main.c
    // declares `cvar_t *capturelimit` and `cvar_t *instantweap` and calls
    // gi.cvar for neither -- nor CTFInit itself -- while CTFCheckRules reads
    // capturelimit->value and Weapon_Generic reads instantweap->value, two null
    // dereferences on the first frame of the first match.  The replay's
    // omission, not Threewave's: upstream q2pro's own CTF game registers both
    // in InitGame and calls CTFInit from it (src/ctf/g_main.c), and the 1999
    // module registers capturelimit and calls CTFInit from g_save.c.
    //
    // Registered in every ruleset because a null pointer is what the fix is
    // for; the SERVERINFO flag and the read are both ruleset-gated instead --
    // Weapon_Generic2 asks for `instantweap` under `ctf` only, so a deathmatch
    // operator who sets the cvar no longer gets Threewave's weapon switch in
    // baseq2.
    capturelimit = gi.cvar("capturelimit", "0", ctfinfo);
    instantweap = gi.cvar("instantweap", "0", ctfinfo);
}

/*
 * Precache CTF items
 */

void CTFPrecache(void)
{
    // The grapple is never spawned, so its precache list is never walked.
    //
    // `PrecacheItem` is reached only from `SpawnItem` and worldspawn's explicit
    // `Blaster` call, and `weapon_grapple` is always owned and never stands in
    // a map -- so its six sounds, its hook model, its view model, its icon and
    // its pickup sound were registered on first use instead, one configstring
    // at a time, mid-round, with the HUD icon missing until then.  The engine
    // allows a late precache rather than erroring on it, which is why this was
    // a hitch and not a crash, and why nothing could see it.
    //
    // The Gladiator donor carries the fix as `PrecacheCTFItems()` under
    // `#ifdef BOT` -- the same fence that hid `ctfteam` and the team skin --
    // and RA2 upstream fixed the identical pattern in its own copy
    // (`rocketarena2@906107f`).  The flags and the four techs are in the
    // donor's list too and are belt-and-braces here: both do spawn in the
    // world, so SpawnItem already reaches them, and PrecacheItem is idempotent
    // and NULL-safe.
    //
    // And the gate, which this function did not have.  Threewave calls
    // it from inside `if (deathmatch->value) if (ctf->value)` in SP_worldspawn;
    // here it was called unconditionally from SpawnEntities, so every single
    // player, coop, deathmatch, arena and tourney map registered 38
    // configstrings of CTF assets -- 9 models, 13 sounds, 16 images, measured
    // off a client on `dm`/q2dm1 and `sp`/base1.  Same class as the tech
    // spawner CTFSpawn() gates below, and invisible to the edict census that
    // caught that one, because a precache is not an entity.
    //
    // The grapple is the one row that is not ctf's alone: RA2's fork was
    // dropped and RA_HookThink() fires Threewave's hook, while
    // give_ammo() puts the Grapple ITEM straight into the inventory rather than
    // through SpawnItem -- so PrecacheItem is never reached under arena either,
    // and gating the whole function on `ctf` would move this defect one ruleset
    // over instead of fixing it.  Tourney's hook is its own (osp_hook.c: world
    // model, flyer sounds) and needs nothing from here.
    if (G_Ruleset() == RULESET_CTF || G_Ruleset() == RULESET_ARENA)
        PrecacheItem(FindItemByClassname("weapon_grapple"));

    if (G_Ruleset() != RULESET_CTF)
        return;

    PrecacheItem(FindItemByClassname("item_flag_team1"));
    PrecacheItem(FindItemByClassname("item_flag_team2"));
    PrecacheItem(FindItemByClassname("item_tech1"));
    PrecacheItem(FindItemByClassname("item_tech2"));
    PrecacheItem(FindItemByClassname("item_tech3"));
    PrecacheItem(FindItemByClassname("item_tech4"));

    imageindex_i_ctf1 =   gi.imageindex("i_ctf1");
    imageindex_i_ctf2 =   gi.imageindex("i_ctf2");
    imageindex_i_ctf1d =  gi.imageindex("i_ctf1d");
    imageindex_i_ctf2d =  gi.imageindex("i_ctf2d");
    imageindex_i_ctf1t =  gi.imageindex("i_ctf1t");
    imageindex_i_ctf2t =  gi.imageindex("i_ctf2t");
    imageindex_i_ctfj =   gi.imageindex("i_ctfj");
    imageindex_sbfctf1 =  gi.imageindex("sbfctf1");
    imageindex_sbfctf2 =  gi.imageindex("sbfctf2");
    imageindex_ctfsb1 =   gi.imageindex("ctfsb1");
    imageindex_ctfsb2 =   gi.imageindex("ctfsb2");
}

/*--------------------------------------------------------------------------*/

char *CTFTeamName(int team)
{
    switch (team) {
    case CTF_TEAM1:
        return "RED";
    case CTF_TEAM2:
        return "BLUE";
    }
    return "UNKNOWN"; // Hanzo pointed out this was spelled wrong as "UKNOWN"
}

char *CTFOtherTeamName(int team)
{
    switch (team) {
    case CTF_TEAM1:
        return "BLUE";
    case CTF_TEAM2:
        return "RED";
    }
    return "UNKNOWN"; // Hanzo pointed out this was spelled wrong as "UKNOWN"
}

int CTFOtherTeam(int team)
{
    switch (team) {
    case CTF_TEAM1:
        return CTF_TEAM2;
    case CTF_TEAM2:
        return CTF_TEAM1;
    }
    return -1; // invalid value
}

/*--------------------------------------------------------------------------*/

// The client being placed is threaded through all three; under `ctf` the
// exclusions it enables are off, so passing `ent` here changes nothing and
// keeps one signature rather than two.
edict_t *SelectRandomDeathmatchSpawnPoint(edict_t *ent);
edict_t *SelectFarthestDeathmatchSpawnPoint(edict_t *ent);
float   PlayersRangeFromSpot(edict_t *spot, edict_t *ent);

void CTFAssignSkin(edict_t *ent, char *s)
{
    int playernum = ent - g_edicts - 1;
    char *p;
    char t[64];

    Q_snprintf(t, sizeof(t), "%s", s);

    if ((p = strchr(t, '/')) != NULL) {
        p[1] = 0;
        // The Gladiator donor's guard, and it sits under the same `#ifdef BOT`
        // fence as the userinfo writes below because it is there for the same
        // reason: a userinfo skin of "/grunt" leaves `t` as "/", and "/ctf_r"
        // is not a model the brain -- or a client -- can resolve.
        if (strlen(t) <= 1)
            Q_strlcpy(t, "male/", sizeof(t));
    } else
        Q_strlcpy(t, "male/", sizeof(t));

    // The team skin goes into `pers.userinfo` as well as on the wire.
    //
    // Threewave writes only the configstring, because a client is the only
    // thing that needs to know.  Gladiator's g_ctf.c adds the userinfo write
    // at all three arms under `#ifdef BOT` -- the same fence that hid
    // `ctfteam` -- and the reason is `bl_main.c`: the brain is told a
    // client's skin from `Info_ValueForKey(pers.userinfo, "skin")`, and
    // `clientsettings[].skin` is the only thing it has to answer "whose side is
    // this player on" with.  Both of its readers are string tests on that
    // field: `BotCTFTeam()` is `strstr(skin, "ctf_r") ? RED : BLUE`, and
    // `BotSameTeam()` compares the half after the '/'.  Left at the player's
    // own choice of skin, every bot reads itself as BLUE -- so it defends the
    // wrong flag -- and reads a team-mate wearing a different skin as an enemy,
    // which is bots shooting their own side.  The identical question is
    // answered for RA2's teams elsewhere; this is CTF's, and unlike RA2's it
    // is the donor's own answer rather than a new one.
    switch (ent->client->resp.ctf_team) {
    case CTF_TEAM1:
        gi.configstring(game.csr.playerskins + playernum, va("%s\\%s%s",
                        ent->client->pers.netname, t, CTF_TEAM1_SKIN));
        Info_SetValueForKey(ent->client->pers.userinfo, "skin",
                            va("%s%s", t, CTF_TEAM1_SKIN));
        break;
    case CTF_TEAM2:
        gi.configstring(game.csr.playerskins + playernum,
                        va("%s\\%s%s", ent->client->pers.netname, t, CTF_TEAM2_SKIN));
        Info_SetValueForKey(ent->client->pers.userinfo, "skin",
                            va("%s%s", t, CTF_TEAM2_SKIN));
        break;
    default:
        gi.configstring(game.csr.playerskins + playernum,
                        va("%s\\%s", ent->client->pers.netname, s));
        Info_SetValueForKey(ent->client->pers.userinfo, "skin", s);
        break;
    }
//  gi.cprintf(ent, PRINT_HIGH, "You have been assigned to %s team.\n", ent->client->pers.netname);
}

// Split from CTFAssignTeam, which is how the Gladiator donor has it and why:
// the balancing body is the answer to "which team is short a player", and a bot
// needs that answer whether or not DF_CTF_FORCEJOIN is set -- a bot has no join
// menu to be sent to instead.  Threewave itself, 1.02 and 1.09b alike, keeps
// the body inline in CTFAssignTeam; the split is Gladiator's.
void CTFForceAssignTeam(gclient_t *who)
{
    edict_t     *player;
    int i;
    int team1count = 0, team2count = 0;

    for (i = 1; i <= game.maxclients; i++) {
        player = &g_edicts[i];

        if (!player->inuse || player->client == who)
            continue;

        switch (player->client->resp.ctf_team) {
        case CTF_TEAM1:
            team1count++;
            break;
        case CTF_TEAM2:
            team2count++;
        }
    }
    if (team1count < team2count)
        who->resp.ctf_team = CTF_TEAM1;
    else if (team2count < team1count)
        who->resp.ctf_team = CTF_TEAM2;
    else if (Q_rand() & 1)
        who->resp.ctf_team = CTF_TEAM1;
    else
        who->resp.ctf_team = CTF_TEAM2;
}

void CTFAssignTeam(gclient_t *who)
{
    edict_t *ent = g_edicts + 1 + (who - game.clients);

    who->resp.ctf_state = 0;

    // A bot is left for CTFStartClient's bot arm, force-join or not.  That arm
    // is what reads `botctfteam` and marks a bot ready during MATCH_SETUP --
    // a bot cannot type `ready` -- and it runs only for a client still on no
    // team, so a force-join assignment made here skipped it: every bot was
    // unready for good and a competition match could not start.
    if (!((int)dmflags->value & DF_CTF_FORCEJOIN) || (ent->flags & FL_BOTCLIENT)) {
        who->resp.ctf_team = CTF_NOTEAM;
        return;
    }

    CTFForceAssignTeam(who);
}

/*
=================
`botfill` under CTF -- the count follows the map and the two bases

The same argument a second ruleset over.  Threewave declares no
capacity at all: there is no `team_maxplayers` here and never was, `matchlock`
locks a match rather than sizing one, and `warn_unbalanced` only warns.  So the
map is the only signal -- and unlike deathmatch there are three pools, because a
CTF client draws from a different one on its first spawn than on every one after
it.  `SelectCTFSpawnPoint` sends a player to its own base while
`resp.ctf_state` is 0 and to `info_player_deathmatch` for ever after, which is
the line that decides this rule: a side seats the smallest of its base and half
the shared pool, and the target is twice that, because a capture game with
uneven sides is not the game.

Taking the base pools alone would be wrong, and it is written down because it
is the obvious thing to try -- the same trap as a non-pickup arena.  Threewave's mappers put spawn points in a base for variety: `q2ctf1`
carries 14 and 16, which read as capacity would say 28 players on a map that is
played 8v8.  Measured across the eight shipped maps, pools after
`G_SpawnPointPool`, `2 * min(shared/2, base1, base2)`:

  | map | shared | bases | target |
  |---|---|---|---|
  | `q2ctf1` | 17 | 12, 14 | **16** |
  | `q2ctf2` | 13 |  8,  7 | **12** |
  | `q2ctf3` | 16 |  7,  7 | **14** |
  | `q2ctf4` |  5 | 10,  8 |  **4** |
  | `q2ctf5` | 20 | 12, 12 | **20** |
  | `q2ctf6` | 14 | 10, 11 | **14** |
  | `q2ctf7` | 30 |  7,  7 | **14** |
  | `q2ctf8` | 36 |  8,  8 | **16** |

Both halves of the `min` earn their place: `q2ctf1`, `q2ctf2`, `q2ctf5` and
`q2ctf6` are bounded by the shared pool they respawn into, `q2ctf3`, `q2ctf7`
and `q2ctf8` by a base that cannot seat the side at the whistle, and `q2ctf4`
by a shared pool of five on a map whose bases would claim 8v8.

`0` is off and nothing here runs.  The ceilings are the caller's (`bl_spawn.c`),
so that every fill settles on one number the same way.
=================
*/
int CTF_BotFillSeats(void)
{
    int seats  = G_SpawnPointPool("info_player_deathmatch") / 2;
    int base1  = G_SpawnPointPool("info_player_team1");
    int base2  = G_SpawnPointPool("info_player_team2");

    // A map with no team spawns at all is a deathmatch map booted under `ctf`,
    // and CTFStartClient still puts everybody on a side.  Its bases cannot bound
    // anything, so they do not: SelectCTFSpawnPoint falls back to the shared
    // pool for the first spawn too, which is the pool already counted.
    if (base1 > 0 && base1 < seats)
        seats = base1;
    if (base2 > 0 && base2 < seats)
        seats = base2;

    return 2 * seats;
}

/*
=================
CTFBotFillName

Which bot the fill should throw out when people arrive, and it is not "any".

`removebot` with no name takes the lowest CLIENT SLOT, which under `ctf` is a
bot on whichever side happened to connect first -- so a server filling to an
even target could still be shrunk 4v4 -> 4v3 -> 4v2, and an even target is the
whole reason this fill exists.  Take a bot off the LARGER side, and where
the sides are level take one off either.  RA_ArenaBotName is the same
function for the same reason one ruleset over.

NULL falls through to the caller's "any bot", which is right when the only bots
left are on the smaller side: a human joined it, and the next tick asks again.
=================
*/
char *CTFBotFillName(void)
{
    edict_t *e;
    int     i, count[2] = { 0, 0 }, want;

    for (i = 0; i < game.maxclients; i++) {
        e = &g_edicts[i + 1];
        if (!e->inuse || !e->client)
            continue;
        if (e->client->resp.ctf_team == CTF_TEAM1)
            count[0]++;
        else if (e->client->resp.ctf_team == CTF_TEAM2)
            count[1]++;
    }

    if (count[0] == count[1])
        return NULL;
    want = count[0] > count[1] ? CTF_TEAM1 : CTF_TEAM2;

    for (i = 0; i < game.maxclients; i++) {
        e = &g_edicts[i + 1];
        if (!e->inuse || !e->client || !(e->flags & FL_BOT))
            continue;
        if (e->client->resp.ctf_team != want)
            continue;
        return e->client->pers.netname;
    }

    return NULL;
}

/*
================
SelectCTFSpawnPoint

go to a ctf point, but NOT the two points closest
to other players
================
*/
edict_t *SelectCTFSpawnPoint(edict_t *ent)
{
    edict_t *spot, *spot1, *spot2;
    int     count = 0;
    int     selection;
    float   range, range1, range2;
    char    *cname;

    if (ent->client->resp.ctf_state) {
        if ((int)(dmflags->value) & DF_SPAWN_FARTHEST)
            return SelectFarthestDeathmatchSpawnPoint(ent);
        else
            return SelectRandomDeathmatchSpawnPoint(ent);
    }

    ent->client->resp.ctf_state++;

    switch (ent->client->resp.ctf_team) {
    case CTF_TEAM1:
        cname = "info_player_team1";
        break;
    case CTF_TEAM2:
        cname = "info_player_team2";
        break;
    default:
        return SelectRandomDeathmatchSpawnPoint(ent);
    }

    spot = NULL;
    range1 = range2 = 99999;
    spot1 = spot2 = NULL;

    while ((spot = G_Find(spot, FOFS(classname), cname)) != NULL) {
        count++;
        range = PlayersRangeFromSpot(spot, ent);
        if (range < range1) {
            range1 = range;
            spot1 = spot;
        } else if (range < range2) {
            range2 = range;
            spot2 = spot;
        }
    }

    if (!count)
        return SelectRandomDeathmatchSpawnPoint(ent);

    if (count <= 2) {
        spot1 = spot2 = NULL;
    } else
        count -= 2;

    selection = Q_rand_uniform(count);

    spot = NULL;
    do {
        spot = G_Find(spot, FOFS(classname), cname);
        if (spot == spot1 || spot == spot2)
            selection++;
    } while (selection--);

    return spot;
}

/*------------------------------------------------------------------------*/
/*
CTFFragBonuses

Calculate the bonuses for flag defense, flag carrier defense, etc.
Note that bonuses are not cumaltive.  You get one, they are in importance
order.
*/
void CTFFragBonuses(edict_t *targ, edict_t *inflictor, edict_t *attacker)
{
    int i;
    edict_t *ent;
    const gitem_t   *flag_item, *enemy_flag_item;
    int otherteam;
    edict_t *flag, *carrier;
    char *c;
    vec3_t v1, v2;

    if (targ->client && attacker->client) {
        if (attacker->client->resp.ghost)
            if (attacker != targ)
                attacker->client->resp.ghost->kills++;
        if (targ->client->resp.ghost)
            targ->client->resp.ghost->deaths++;
    }

    // no bonus for fragging yourself
    if (!targ->client || !attacker->client || targ == attacker)
        return;

    otherteam = CTFOtherTeam(targ->client->resp.ctf_team);
    if (otherteam < 0)
        return; // whoever died isn't on a team

    // same team, if the flag at base, check to he has the enemy flag
    if (targ->client->resp.ctf_team == CTF_TEAM1) {
        flag_item = flag1_item;
        enemy_flag_item = flag2_item;
    } else {
        flag_item = flag2_item;
        enemy_flag_item = flag1_item;
    }

    // did the attacker frag the flag carrier?
    if (targ->client->pers.inventory[ITEM_INDEX(enemy_flag_item)]) {
        attacker->client->resp.ctf_lastfraggedcarrier = level.time;
        attacker->client->resp.score += CTF_FRAG_CARRIER_BONUS;
        gi.cprintf(attacker, PRINT_MEDIUM, "BONUS: %d points for fragging enemy flag carrier.\n",
                   CTF_FRAG_CARRIER_BONUS);

        // the target had the flag, clear the hurt carrier
        // field on the other team
        for (i = 1; i <= game.maxclients; i++) {
            ent = g_edicts + i;
            if (ent->inuse && ent->client->resp.ctf_team == otherteam)
                ent->client->resp.ctf_lasthurtcarrier = 0;
        }
        return;
    }

    if (targ->client->resp.ctf_lasthurtcarrier &&
        level.time - targ->client->resp.ctf_lasthurtcarrier < CTF_CARRIER_DANGER_PROTECT_TIMEOUT &&
        !attacker->client->pers.inventory[ITEM_INDEX(flag_item)]) {
        // attacker is on the same team as the flag carrier and
        // fragged a guy who hurt our flag carrier
        attacker->client->resp.score += CTF_CARRIER_DANGER_PROTECT_BONUS;
        gi.bprintf(PRINT_MEDIUM, "%s defends %s's flag carrier against an agressive enemy\n",
                   attacker->client->pers.netname,
                   CTFTeamName(attacker->client->resp.ctf_team));
        if (attacker->client->resp.ghost)
            attacker->client->resp.ghost->carrierdef++;
        return;
    }

    // flag and flag carrier area defense bonuses

    // we have to find the flag and carrier entities

    // find the flag
    switch (attacker->client->resp.ctf_team) {
    case CTF_TEAM1:
        c = "item_flag_team1";
        break;
    case CTF_TEAM2:
        c = "item_flag_team2";
        break;
    default:
        return;
    }

    flag = NULL;
    while ((flag = G_Find(flag, FOFS(classname), c)) != NULL) {
        if (!(flag->spawnflags & DROPPED_ITEM))
            break;
    }

    if (!flag)
        return; // can't find attacker's flag

    // find attacker's team's flag carrier
    for (i = 1; i <= game.maxclients; i++) {
        carrier = g_edicts + i;
        if (carrier->inuse &&
            carrier->client->pers.inventory[ITEM_INDEX(flag_item)])
            break;
        carrier = NULL;
    }

    // ok we have the attackers flag and a pointer to the carrier

    // check to see if we are defending the base's flag
    VectorSubtract(targ->s.origin, flag->s.origin, v1);
    VectorSubtract(attacker->s.origin, flag->s.origin, v2);

    if ((VectorLength(v1) < CTF_TARGET_PROTECT_RADIUS ||
         VectorLength(v2) < CTF_TARGET_PROTECT_RADIUS ||
         loc_CanSee(flag, targ) || loc_CanSee(flag, attacker)) &&
        attacker->client->resp.ctf_team != targ->client->resp.ctf_team) {
        // we defended the base flag
        attacker->client->resp.score += CTF_FLAG_DEFENSE_BONUS;
        if (flag->solid == SOLID_NOT)
            gi.bprintf(PRINT_MEDIUM, "%s defends the %s base.\n",
                       attacker->client->pers.netname,
                       CTFTeamName(attacker->client->resp.ctf_team));
        else
            gi.bprintf(PRINT_MEDIUM, "%s defends the %s flag.\n",
                       attacker->client->pers.netname,
                       CTFTeamName(attacker->client->resp.ctf_team));
        if (attacker->client->resp.ghost)
            attacker->client->resp.ghost->basedef++;
        return;
    }

    if (carrier && carrier != attacker) {
        // v2, not v1: Threewave wrote both distances into v1 (port_ctf and the
        // 1999 module alike), so the target's distance from the carrier was
        // never measured and v2 was still attacker->flag from the test above.
        VectorSubtract(targ->s.origin, carrier->s.origin, v1);
        VectorSubtract(attacker->s.origin, carrier->s.origin, v2);

        if (VectorLength(v1) < CTF_ATTACKER_PROTECT_RADIUS ||
            VectorLength(v2) < CTF_ATTACKER_PROTECT_RADIUS ||
            loc_CanSee(carrier, targ) || loc_CanSee(carrier, attacker)) {
            attacker->client->resp.score += CTF_CARRIER_PROTECT_BONUS;
            gi.bprintf(PRINT_MEDIUM, "%s defends the %s's flag carrier.\n",
                       attacker->client->pers.netname,
                       CTFTeamName(attacker->client->resp.ctf_team));
            if (attacker->client->resp.ghost)
                attacker->client->resp.ghost->carrierdef++;
            return;
        }
    }
}

void CTFCheckHurtCarrier(edict_t *targ, edict_t *attacker)
{
    const gitem_t   *flag_item;

    if (!targ->client || !attacker->client)
        return;

    if (targ->client->resp.ctf_team == CTF_TEAM1)
        flag_item = flag2_item;
    else
        flag_item = flag1_item;

    if (targ->client->pers.inventory[ITEM_INDEX(flag_item)] &&
        targ->client->resp.ctf_team != attacker->client->resp.ctf_team)
        attacker->client->resp.ctf_lasthurtcarrier = level.time;
}

/*------------------------------------------------------------------------*/

void CTFResetFlag(int ctf_team)
{
    char *c;
    edict_t *ent;

    switch (ctf_team) {
    case CTF_TEAM1:
        c = "item_flag_team1";
        break;
    case CTF_TEAM2:
        c = "item_flag_team2";
        break;
    default:
        return;
    }

    ent = NULL;
    while ((ent = G_Find(ent, FOFS(classname), c)) != NULL) {
        if (ent->spawnflags & DROPPED_ITEM)
            G_FreeEdict(ent);
        else {
            ent->svflags &= ~SVF_NOCLIENT;
            ent->solid = SOLID_TRIGGER;
            gi.linkentity(ent);
            ent->s.event = EV_ITEM_RESPAWN;
        }
    }
}

void CTFResetFlags(void)
{
    CTFResetFlag(CTF_TEAM1);
    CTFResetFlag(CTF_TEAM2);
}

bool CTFPickup_Flag(edict_t *ent, edict_t *other)
{
    int ctf_team;
    int i;
    edict_t *player;
    const gitem_t   *flag_item, *enemy_flag_item;

    // figure out what team this flag is
    if (strcmp(ent->classname, "item_flag_team1") == 0)
        ctf_team = CTF_TEAM1;
    else if (strcmp(ent->classname, "item_flag_team2") == 0)
        ctf_team = CTF_TEAM2;
    else {
        gi.cprintf(ent, PRINT_HIGH, "Don't know what team the flag is on.\n");
        return false;
    }

    // same team, if the flag at base, check to he has the enemy flag
    if (ctf_team == CTF_TEAM1) {
        flag_item = flag1_item;
        enemy_flag_item = flag2_item;
    } else {
        flag_item = flag2_item;
        enemy_flag_item = flag1_item;
    }

    if (ctf_team == other->client->resp.ctf_team) {

        if (!(ent->spawnflags & DROPPED_ITEM)) {
            // the flag is at home base.  if the player has the enemy
            // flag, he's just won!

            if (other->client->pers.inventory[ITEM_INDEX(enemy_flag_item)]) {
                IG_CapTimeCapture(other, CTFOtherTeamName(ctf_team)); // IG: IG-52 the message, with the capture's time
                IG_CtfEvent("capture", other, ctf_team == CTF_TEAM1 ? CTF_TEAM2 : CTF_TEAM1); // IG: CTF benchmark
                other->client->pers.inventory[ITEM_INDEX(enemy_flag_item)] = 0;

                ctfgame.last_flag_capture = level.time;
                ctfgame.last_capture_team = ctf_team;
                if (ctf_team == CTF_TEAM1)
                    ctfgame.team1++;
                else
                    ctfgame.team2++;

                gi.sound(ent, CHAN_RELIABLE + CHAN_NO_PHS_ADD + CHAN_VOICE, gi.soundindex("ctf/flagcap.wav"), 1, ATTN_NONE, 0);

                // other gets another 10 frag bonus
                other->client->resp.score += CTF_CAPTURE_BONUS;
                if (other->client->resp.ghost)
                    other->client->resp.ghost->caps++;

                // Ok, let's do the player loop, hand out the bonuses
                for (i = 1; i <= game.maxclients; i++) {
                    player = &g_edicts[i];
                    if (!player->inuse)
                        continue;

                    if (player->client->resp.ctf_team != other->client->resp.ctf_team)
                        player->client->resp.ctf_lasthurtcarrier = -5;
                    else if (player->client->resp.ctf_team == other->client->resp.ctf_team) {
                        if (player != other)
                            player->client->resp.score += CTF_TEAM_BONUS;
                        // award extra points for capture assists
                        if (player->client->resp.ctf_lastreturnedflag + CTF_RETURN_FLAG_ASSIST_TIMEOUT > level.time) {
                            gi.bprintf(PRINT_HIGH, "%s gets an assist for returning the flag!\n", player->client->pers.netname);
                            player->client->resp.score += CTF_RETURN_FLAG_ASSIST_BONUS;
                        }
                        if (player->client->resp.ctf_lastfraggedcarrier + CTF_FRAG_CARRIER_ASSIST_TIMEOUT > level.time) {
                            gi.bprintf(PRINT_HIGH, "%s gets an assist for fragging the flag carrier!\n", player->client->pers.netname);
                            player->client->resp.score += CTF_FRAG_CARRIER_ASSIST_BONUS;
                        }
                    }
                }

                CTFResetFlags();
                return false;
            }
            return false; // its at home base already
        }
        // hey, its not home.  return it by teleporting it back
        gi.bprintf(PRINT_HIGH, "%s returned the %s flag!\n",
                   other->client->pers.netname, CTFTeamName(ctf_team));
        IG_CtfEvent("return", other, ctf_team); // IG: CTF benchmark
        other->client->resp.score += CTF_RECOVERY_BONUS;
        other->client->resp.ctf_lastreturnedflag = level.time;
        gi.sound(ent, CHAN_RELIABLE + CHAN_NO_PHS_ADD + CHAN_VOICE, gi.soundindex("ctf/flagret.wav"), 1, ATTN_NONE, 0);
        //CTFResetFlag will remove this entity!  We must return false
        CTFResetFlag(ctf_team);
        return false;
    }

    // hey, its not our flag, pick it up
    gi.bprintf(PRINT_HIGH, "%s got the %s flag!\n",
               other->client->pers.netname, CTFTeamName(ctf_team));
    IG_CtfEvent((ent->spawnflags & DROPPED_ITEM) ? "repickup" : "take", other, ctf_team); // IG: CTF benchmark
    other->client->resp.score += CTF_FLAG_BONUS;

    other->client->pers.inventory[ITEM_INDEX(flag_item)] = 1;
    other->client->resp.ctf_flagsince = level.time;
    IG_CapTimeTake(other, !(ent->spawnflags & DROPPED_ITEM)); // IG: IG-52 capture times

    // pick up the flag
    // if it's not a dropped flag, we just make is disappear
    // if it's dropped, it will be removed by the pickup caller
    if (!(ent->spawnflags & DROPPED_ITEM)) {
        ent->flags |= FL_RESPAWN;
        ent->svflags |= SVF_NOCLIENT;
        ent->solid = SOLID_NOT;
    }
    return true;
}

void CTFDropFlagTouch(edict_t *ent, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    // owner (who dropped us) can't touch for two secs
    //
    // The constant is in frames, and it had been left in seconds.
    // Threewave writes `nextthink - level.time > CTF_AUTO_FLAG_RETURN_TIMEOUT-2`
    // where `nextthink` is SECONDS and counts 30 down to 0, so `> 28` is true
    // for exactly the first two.  The q2pro port converted `nextthink` to a
    // frame count -- CTFDeadDropFlag sets it to `level.framenum + 30 *
    // BASE_FRAMERATE` -- and did not scale the constant with it, so the
    // remaining-FRAME count 300..0 was compared against 28 and the two-second
    // lockout became 272 frames, 27.2 s of the flag's 30 s life: a killed
    // carrier could effectively never retake the flag he had just lost.
    //
    // `tools/units.py` cannot see this class -- there is no `level.time` in the
    // expression for its two greps to key on -- so it is a `nextthink` DELTA
    // compared against a bare literal, which is a third form.
    if (other == ent->owner &&
        ent->nextthink - level.framenum >
        (CTF_AUTO_FLAG_RETURN_TIMEOUT - 2) * BASE_FRAMERATE)
        return;

    Touch_Item(ent, other, plane, surf);
}

void CTFDropFlagThink(edict_t *ent)
{
    // auto return the flag
    // reset flag will remove ourselves
    if (strcmp(ent->classname, "item_flag_team1") == 0) {
        CTFResetFlag(CTF_TEAM1);
        gi.bprintf(PRINT_HIGH, "The %s flag has returned!\n",
                   CTFTeamName(CTF_TEAM1));
        IG_CtfEvent("autoreturn", NULL, CTF_TEAM1); // IG: CTF benchmark
    } else if (strcmp(ent->classname, "item_flag_team2") == 0) {
        CTFResetFlag(CTF_TEAM2);
        gi.bprintf(PRINT_HIGH, "The %s flag has returned!\n",
                   CTFTeamName(CTF_TEAM2));
        IG_CtfEvent("autoreturn", NULL, CTF_TEAM2); // IG: CTF benchmark
    }
}

// Called from PlayerDie, to drop the flag from a dying player
void CTFDeadDropFlag(edict_t *self)
{
    edict_t *dropped = NULL;

    if (self->client->pers.inventory[ITEM_INDEX(flag1_item)]) {
        dropped = Drop_Item(self, flag1_item);
        self->client->pers.inventory[ITEM_INDEX(flag1_item)] = 0;
        gi.bprintf(PRINT_HIGH, "%s lost the %s flag!\n",
                   self->client->pers.netname, CTFTeamName(CTF_TEAM1));
        IG_CtfEvent("lost", self, CTF_TEAM1); // IG: CTF benchmark
    } else if (self->client->pers.inventory[ITEM_INDEX(flag2_item)]) {
        dropped = Drop_Item(self, flag2_item);
        self->client->pers.inventory[ITEM_INDEX(flag2_item)] = 0;
        gi.bprintf(PRINT_HIGH, "%s lost the %s flag!\n",
                   self->client->pers.netname, CTFTeamName(CTF_TEAM2));
        IG_CtfEvent("lost", self, CTF_TEAM2); // IG: CTF benchmark
    }

    if (dropped) {
        dropped->think = CTFDropFlagThink;
        dropped->nextthink = level.framenum + CTF_AUTO_FLAG_RETURN_TIMEOUT * BASE_FRAMERATE;
        dropped->touch = CTFDropFlagTouch;
    }
}

void CTFDrop_Flag(edict_t *ent, const gitem_t *item)
{
    if (Q_rand() & 1)
        gi.cprintf(ent, PRINT_HIGH, "Only lusers drop flags.\n");
    else
        gi.cprintf(ent, PRINT_HIGH, "Winners don't drop flags.\n");
}

void CTFFlagThink(edict_t *ent)
{
    if (ent->solid != SOLID_NOT)
        ent->s.frame = 173 + (((ent->s.frame - 173) + 1) % 16);
    ent->nextthink = level.framenum + 1;
}

void CTFFlagSetup(edict_t *ent)
{
    trace_t     tr;
    vec3_t      dest;

    VectorSet(ent->mins, -15, -15, -15);
    VectorSet(ent->maxs, 15, 15, 15);

    if (ent->model)
        gi.setmodel(ent, ent->model);
    else
        gi.setmodel(ent, ent->item->world_model);
    ent->solid = SOLID_TRIGGER;
    ent->movetype = MOVETYPE_TOSS;
    ent->touch = Touch_Item;

    VectorCopy(ent->s.origin, dest);
    dest[2] -= 128;

    tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, dest, ent, MASK_SOLID);
    if (tr.startsolid) {
        gi.dprintf("CTFFlagSetup: %s startsolid at %s\n", ent->classname, vtos(ent->s.origin));
        G_FreeEdict(ent);
        return;
    }

    VectorCopy(tr.endpos, ent->s.origin);

    gi.linkentity(ent);

    ent->nextthink = level.framenum + 1;
    ent->think = CTFFlagThink;
}

void CTFEffects(edict_t *player)
{
    player->s.effects &= ~(EF_FLAG1 | EF_FLAG2);
    if (player->health > 0) {
        if (player->client->pers.inventory[ITEM_INDEX(flag1_item)]) {
            player->s.effects |= EF_FLAG1;
        }
        if (player->client->pers.inventory[ITEM_INDEX(flag2_item)]) {
            player->s.effects |= EF_FLAG2;
        }
    }

    if (player->client->pers.inventory[ITEM_INDEX(flag1_item)])
        player->s.modelindex3 = gi.modelindex("players/male/flag1.md2");
    else if (player->client->pers.inventory[ITEM_INDEX(flag2_item)])
        player->s.modelindex3 = gi.modelindex("players/male/flag2.md2");
    else
        player->s.modelindex3 = 0;
}

// called when we enter the intermission
void CTFCalcScores(void)
{
    int i;

    ctfgame.total1 = ctfgame.total2 = 0;
    for (i = 0; i < game.maxclients; i++) {
        if (!g_edicts[i + 1].inuse)
            continue;
        if (game.clients[i].resp.ctf_team == CTF_TEAM1)
            ctfgame.total1 += game.clients[i].resp.score;
        else if (game.clients[i].resp.ctf_team == CTF_TEAM2)
            ctfgame.total2 += game.clients[i].resp.score;
    }
}

void CTFID_f(edict_t *ent)
{
    if (ent->client->resp.id_state) {
        gi.cprintf(ent, PRINT_HIGH, "Disabling player identication display.\n");
        ent->client->resp.id_state = false;
    } else {
        gi.cprintf(ent, PRINT_HIGH, "Activating player identication display.\n");
        ent->client->resp.id_state = true;
    }
}

static void CTFSetIDView(edict_t *ent)
{
    vec3_t  forward, dir;
    trace_t tr;
    edict_t *who, *best;
    float   bd = 0, d;
    int i;

    // only check every few frames
    if (level.time - ent->client->resp.lastidtime < 0.25f)
        return;
    ent->client->resp.lastidtime = level.time;

    G_SetStat(ent, SID_CTF_ID_VIEW, 0);
    G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, 0);

    AngleVectors(ent->client->v_angle, forward, NULL, NULL);
    VectorScale(forward, 1024, forward);
    VectorAdd(ent->s.origin, forward, forward);
    tr = gi.trace(ent->s.origin, NULL, NULL, forward, ent, MASK_SOLID);
    if (tr.fraction < 1 && tr.ent && tr.ent->client) {
        G_SetStat(ent, SID_CTF_ID_VIEW, game.csr.general + (tr.ent - g_edicts - 1));
        if (tr.ent->client->resp.ctf_team == CTF_TEAM1)
            G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, imageindex_sbfctf1);
        else if (tr.ent->client->resp.ctf_team == CTF_TEAM2)
            G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, imageindex_sbfctf2);
        return;
    }

    AngleVectors(ent->client->v_angle, forward, NULL, NULL);
    best = NULL;
    for (i = 1; i <= game.maxclients; i++) {
        who = g_edicts + i;
        if (!who->inuse || who->solid == SOLID_NOT)
            continue;
        VectorSubtract(who->s.origin, ent->s.origin, dir);
        VectorNormalize(dir);
        d = DotProduct(forward, dir);
        if (d > bd && loc_CanSee(ent, who)) {
            bd = d;
            best = who;
        }
    }
    if (bd > 0.90f) {
        G_SetStat(ent, SID_CTF_ID_VIEW, game.csr.general + (best - g_edicts - 1));
        if (best->client->resp.ctf_team == CTF_TEAM1)
            G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, imageindex_sbfctf1);
        else if (best->client->resp.ctf_team == CTF_TEAM2)
            G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, imageindex_sbfctf2);
    }
}

void SetCTFStats(edict_t *ent)
{
    const gitem_t   *tech;
    int i;
    int p1, p2;
    edict_t *e;

    if (ctfgame.match > MATCH_NONE)
        G_SetStat(ent, SID_CTF_MATCH, CONFIG_CTF_MATCH);
    else
        G_SetStat(ent, SID_CTF_MATCH, 0);

    if (ctfgame.warnactive)
        G_SetStat(ent, SID_CTF_TEAMINFO, CONFIG_CTF_TEAMINFO);
    else
        G_SetStat(ent, SID_CTF_TEAMINFO, 0);

    //ghosting
    if (ent->client->resp.ghost) {
        ent->client->resp.ghost->score = ent->client->resp.score;
        Q_strlcpy(ent->client->resp.ghost->netname, ent->client->pers.netname,
                  sizeof(ent->client->resp.ghost->netname));
        ent->client->resp.ghost->number = ent->s.number;
    }

    // logo headers for the frag display
    G_SetStat(ent, SID_CTF_TEAM1_HEADER, imageindex_ctfsb1);
    G_SetStat(ent, SID_CTF_TEAM2_HEADER, imageindex_ctfsb2);

    // if during intermission, we must blink the team header of the winning team
    if (level.intermission_framenum && (level.framenum & 8)) { // blink 1/8th second
        // note that ctfgame.total[12] is set when we go to intermission
        if (ctfgame.team1 > ctfgame.team2)
            G_SetStat(ent, SID_CTF_TEAM1_HEADER, 0);
        else if (ctfgame.team2 > ctfgame.team1)
            G_SetStat(ent, SID_CTF_TEAM2_HEADER, 0);
        else if (ctfgame.total1 > ctfgame.total2) // frag tie breaker
            G_SetStat(ent, SID_CTF_TEAM1_HEADER, 0);
        else if (ctfgame.total2 > ctfgame.total1)
            G_SetStat(ent, SID_CTF_TEAM2_HEADER, 0);
        else { // tie game!
            G_SetStat(ent, SID_CTF_TEAM1_HEADER, 0);
            G_SetStat(ent, SID_CTF_TEAM2_HEADER, 0);
        }
    }

    // tech icon
    i = 0;
    G_SetStat(ent, SID_CTF_TECH, 0);
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            ent->client->pers.inventory[ITEM_INDEX(tech)]) {
            G_SetStat(ent, SID_CTF_TECH, gi.imageindex(tech->icon));
            break;
        }
        i++;
    }

    // figure out what icon to display for team logos
    // three states:
    //   flag at base
    //   flag taken
    //   flag dropped
    p1 = imageindex_i_ctf1;
    e = G_Find(NULL, FOFS(classname), "item_flag_team1");
    if (e != NULL) {
        if (e->solid == SOLID_NOT) {
            int i;

            // not at base
            // check if on player
            p1 = imageindex_i_ctf1d; // default to dropped
            for (i = 1; i <= game.maxclients; i++)
                if (g_edicts[i].inuse &&
                    g_edicts[i].client->pers.inventory[ITEM_INDEX(flag1_item)]) {
                    // enemy has it
                    p1 = imageindex_i_ctf1t;
                    break;
                }
        } else if (e->spawnflags & DROPPED_ITEM)
            p1 = imageindex_i_ctf1d; // must be dropped
    }
    p2 = imageindex_i_ctf2;
    e = G_Find(NULL, FOFS(classname), "item_flag_team2");
    if (e != NULL) {
        if (e->solid == SOLID_NOT) {
            int i;

            // not at base
            // check if on player
            p2 = imageindex_i_ctf2d; // default to dropped
            for (i = 1; i <= game.maxclients; i++)
                if (g_edicts[i].inuse &&
                    g_edicts[i].client->pers.inventory[ITEM_INDEX(flag2_item)]) {
                    // enemy has it
                    p2 = imageindex_i_ctf2t;
                    break;
                }
        } else if (e->spawnflags & DROPPED_ITEM)
            p2 = imageindex_i_ctf2d; // must be dropped
    }

    G_SetStat(ent, SID_CTF_TEAM1_PIC, p1);
    G_SetStat(ent, SID_CTF_TEAM2_PIC, p2);

    if (ctfgame.last_flag_capture && level.time - ctfgame.last_flag_capture < 5) {
        if (ctfgame.last_capture_team == CTF_TEAM1)
            if (level.framenum & 8)
                G_SetStat(ent, SID_CTF_TEAM1_PIC, p1);
            else
                G_SetStat(ent, SID_CTF_TEAM1_PIC, 0);
        else if (level.framenum & 8)
            G_SetStat(ent, SID_CTF_TEAM2_PIC, p2);
        else
            G_SetStat(ent, SID_CTF_TEAM2_PIC, 0);
    }

    G_SetStat(ent, SID_CTF_TEAM1_CAPS, ctfgame.team1);
    G_SetStat(ent, SID_CTF_TEAM2_CAPS, ctfgame.team2);

    G_SetStat(ent, SID_CTF_FLAG_PIC, 0);
    if (ent->client->resp.ctf_team == CTF_TEAM1 &&
        ent->client->pers.inventory[ITEM_INDEX(flag2_item)] &&
        (level.framenum & 8))
        G_SetStat(ent, SID_CTF_FLAG_PIC, imageindex_i_ctf2);

    else if (ent->client->resp.ctf_team == CTF_TEAM2 &&
             ent->client->pers.inventory[ITEM_INDEX(flag1_item)] &&
             (level.framenum & 8))
        G_SetStat(ent, SID_CTF_FLAG_PIC, imageindex_i_ctf1);

    G_SetStat(ent, SID_CTF_JOINED_TEAM1_PIC, 0);
    G_SetStat(ent, SID_CTF_JOINED_TEAM2_PIC, 0);
    if (ent->client->resp.ctf_team == CTF_TEAM1)
        G_SetStat(ent, SID_CTF_JOINED_TEAM1_PIC, imageindex_i_ctfj);
    else if (ent->client->resp.ctf_team == CTF_TEAM2)
        G_SetStat(ent, SID_CTF_JOINED_TEAM2_PIC, imageindex_i_ctfj);

    if (ent->client->resp.id_state)
        CTFSetIDView(ent);
    else {
        G_SetStat(ent, SID_CTF_ID_VIEW, 0);
        G_SetStat(ent, SID_CTF_ID_VIEW_COLOR, 0);
    }

    IG_HudStats(ent);   // IG: IG-64 the role and speed lines (ig_hud)
}

/*------------------------------------------------------------------------*/

/*QUAKED info_player_team1 (1 0 0) (-16 -16 -24) (16 16 32)
potential team1 spawning position for ctf games
*/
void SP_info_player_team1(edict_t *self)
{
}

/*QUAKED info_player_team2 (0 0 1) (-16 -16 -24) (16 16 32)
potential team2 spawning position for ctf games
*/
void SP_info_player_team2(edict_t *self)
{
}

/*------------------------------------------------------------------------*/
/* GRAPPLE                                                                */
/*------------------------------------------------------------------------*/

// A player's `ctf_grapple` can outlive the hook it names.  A mover whose blocked
// arm cannot push a flying hook explodes it (BecomeExplosion1 -> G_FreeEdict)
// with no word to the owner, and the freed slot is soon somebody's rocket or a
// dropped item.  So the pointer is believed only while it names an in-use hook
// that this player owns -- a hook by its touch, because the owner alone is also
// true of the player's own rocket in that slot; otherwise it is a hook that is
// already gone, and letting go of it means forgetting it, never freeing what is
// there now.  Tourney's hook is the same field (G_PlayerResetGrapple).
bool CTFOwnsGrapple(edict_t *ent)
{
    edict_t *hook = ent->client ? ent->client->ctf_grapple : NULL;

    if (!hook || !hook->inuse || hook->owner != ent)
        return false;
    return hook->touch == CTFGrappleTouch ||
           (G_IsOspRuleset() && OSP_IsHook(hook));
}

void CTFForgetGrapple(gclient_t *cl)
{
    cl->ctf_grapple = NULL;
    cl->ctf_grapplereleasetime = level.time;
    cl->ctf_grapplestate = CTF_GRAPPLE_STATE_FLY; // we're firing, not on hook
    cl->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
}

// ent is player
void CTFPlayerResetGrapple(edict_t *ent)
{
    if (!ent->client || !ent->client->ctf_grapple)
        return;
    if (CTFOwnsGrapple(ent))
        CTFResetGrapple(ent->client->ctf_grapple);
    else
        CTFForgetGrapple(ent->client);
}

// self is grapple, not player.  The hook goes whoever still points at it, and
// only an owner that points at THIS hook is released with it: Threewave freed
// the hook only while its owner had some grapple, so a hook whose owner had
// gone -- a disconnect, a bot removed -- stayed in the world for the rest of the
// level, and one whose owner had fired again took the new hook's pointer.
void CTFResetGrapple(edict_t *self)
{
    gclient_t *cl;

    if (!self->inuse)
        return;

    cl = (self->owner && self->owner->client &&
          self->owner->client->ctf_grapple == self) ? self->owner->client : NULL;
    if (cl) {
        float volume = 1.0f;

        if (cl->silencer_shots)
            volume = 0.2f;

        gi.sound(self->owner, CHAN_RELIABLE + CHAN_WEAPON, gi.soundindex("weapons/grapple/grreset.wav"), volume, ATTN_NORM, 0);
        CTFForgetGrapple(cl);
    }
    G_FreeEdict(self);
}

void CTFGrappleTouch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    float volume = 1.0f;

    if (other == self->owner)
        return;

    // A hook its owner no longer points at is nobody's, and it goes on its
    // first contact -- tourney's guard (osp_hook.c), asked here before the
    // state test because the state is the owner's CURRENT hook's.  Past this
    // line it wrote PULL into an owner whose other hook was still in the air,
    // winching them at it, and then hung SOLID_NOT with no think to free it.
    // CTFResetGrapple releases only an owner pointing at the hook it frees.
    if (self->owner->client->ctf_grapple != self) {
        CTFResetGrapple(self);
        return;
    }

    if (self->owner->client->ctf_grapplestate != CTF_GRAPPLE_STATE_FLY)
        return;

    if (surf && (surf->flags & SURF_SKY)) {
        CTFResetGrapple(self);
        return;
    }

    VectorCopy(vec3_origin, self->velocity);

    PlayerNoise(self->owner, self->s.origin, PNOISE_IMPACT);

    if (other->takedamage) {
        T_Damage(other, self, self->owner, self->velocity, self->s.origin, plane ? plane->normal : NULL, self->dmg, 1, 0, MOD_GRAPPLE);
        CTFResetGrapple(self);
        return;
    }

    self->owner->client->ctf_grapplestate = CTF_GRAPPLE_STATE_PULL; // we're on hook
    self->enemy = other;

    self->solid = SOLID_NOT;

    if (self->owner->client->silencer_shots)
        volume = 0.2f;

    if (IG_HookLatchFx(self, other, plane, volume))   // IG: LMCTF bite sound and sparks
        return;
    gi.sound(self->owner, CHAN_RELIABLE + CHAN_WEAPON, gi.soundindex("weapons/grapple/grpull.wav"), volume, ATTN_NORM, 0);
    gi.sound(self, CHAN_WEAPON, gi.soundindex("weapons/grapple/grhit.wav"), volume, ATTN_NORM, 0);

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPARKS);
    gi.WritePosition(self->s.origin);
    if (!plane)
        gi.WriteDir(vec3_origin);
    else
        gi.WriteDir(plane ? plane->normal : NULL);
    gi.multicast(self->s.origin, MULTICAST_PVS);
}

// draw beam between grapple and self
void CTFGrappleDrawCable(edict_t *self)
{
    vec3_t  offset, start, end, f, r;
    vec3_t  dir;
    float   distance;

    IG_HookHand(self);      // IG: the hand in old_origin, for the bots
    if (IG_HookType() == IG_HOOK_LMCTF) {   // IG: LMCTF's cable and sounds instead
        IG_HookFrame(self);
        return;
    }

    AngleVectors(self->owner->client->v_angle, f, r, NULL);
    VectorSet(offset, 16, 16, self->owner->viewheight - 8);
    P_ProjectSource(self->owner->client, self->owner->s.origin, offset, f, r, start);

    VectorSubtract(start, self->owner->s.origin, offset);

    VectorSubtract(start, self->s.origin, dir);
    distance = VectorLength(dir);
    // don't draw cable if close
    if (distance < 64)
        return;

#if 0
    if (distance > 256)
        return;

    // check for min/max pitch
    vectoangles(dir, angles);
    if (angles[0] < -180)
        angles[0] += 360;
    if (fabs(angles[0]) > 45)
        return;

    trace_t tr; //!!

    tr = gi.trace(start, NULL, NULL, self->s.origin, self, MASK_SHOT);
    if (tr.ent != self) {
        CTFResetGrapple(self);
        return;
    }
#endif

    // adjust start for beam origin being in middle of a segment
//  VectorMA (start, 8, f, start);

    VectorCopy(self->s.origin, end);
    // adjust end z for end spot since the monster is currently dead
//  end[2] = self->absmin[2] + self->size[2] / 2;

    // The laserhook.  Threewave shipped both renderings and chose between
    // them with `#if 1 //def USE_GRAPPLE_CABLE`; the choice is a runtime cvar
    // here because the brain has to be told which one is in play (the
    // `laserhook` libvar) and a compile-time switch cannot be reported.
    gi.WriteByte(svc_temp_entity);
    if (laserhook->value) {
        gi.WriteByte(TE_MEDIC_CABLE_ATTACK);
        gi.WriteShort(self - g_edicts);
        gi.WritePosition(end);
        gi.WritePosition(start);
    } else {
        gi.WriteByte(TE_GRAPPLE_CABLE);
        gi.WriteShort(self->owner - g_edicts);
        gi.WritePosition(self->owner->s.origin);
        gi.WritePosition(end);
        gi.WritePosition(offset);
    }
    gi.multicast(self->s.origin, MULTICAST_PVS);
}


// pull the player toward the grapple
void CTFGrapplePull(edict_t *self)
{
    // The offhand hook releases from `hookoff` rather than from letting go of
    // the attack button, so its release is handled here rather than in
    // CTFWeapon_Grapple.
    if (self->owner->client->ctf_hookstate & CTF_HOOK_STATE_ON) {
        if (self->owner->client->ctf_hookstate & CTF_HOOK_STATE_TURNOFF) {
            self->owner->client->ctf_hookstate = 0;
            CTFResetGrapple(self);
            return;
        }
    }

    vec3_t hookdir, v;
    float vlen;

    // `pers.weapon` is checked for NULL, which Threewave does not do: this is
    // the same defect in the second of the two functions that has it, and the
    // offhand hook makes it reachable in a way 1999 was not -- the grapple can
    // now be out while the player is holding anything at all, or nothing.  A
    // client between InitClientPersistant and its first ChangeWeapon has no
    // weapon; the answer for it is "the grapple is not what I am holding", so
    // the whole test is false and the hook stays out.
    if (self->owner->client->pers.weapon &&
        strcmp(self->owner->client->pers.weapon->classname, "weapon_grapple") == 0 &&
        !self->owner->client->newweapon &&
        self->owner->client->weaponstate != WEAPON_FIRING &&
        self->owner->client->weaponstate != WEAPON_ACTIVATING) {
        CTFResetGrapple(self);
        return;
    }

    if (self->enemy) {
        if (self->enemy->solid == SOLID_NOT) {
            CTFResetGrapple(self);
            return;
        }
        if (self->enemy->solid == SOLID_BBOX) {
            VectorScale(self->enemy->size, 0.5f, v);
            VectorAdd(v, self->enemy->s.origin, v);
            VectorAdd(v, self->enemy->mins, self->s.origin);
            gi.linkentity(self);
        } else
            VectorCopy(self->enemy->velocity, self->velocity);
        if (self->enemy->takedamage &&
            !CheckTeamDamage(self->enemy, self->owner)) {
            float volume = 1.0f;

            if (self->owner->client->silencer_shots)
                volume = 0.2f;

            T_Damage(self->enemy, self, self->owner, self->velocity, self->s.origin, vec3_origin, 1, 1, 0, MOD_GRAPPLE);
            gi.sound(self, CHAN_WEAPON, gi.soundindex("weapons/grapple/grhurt.wav"), volume, ATTN_NORM, 0);
        }
        if (self->enemy->deadflag) { // he died
            CTFResetGrapple(self);
            return;
        }
    }

    CTFGrappleDrawCable(self);

    if (self->owner->client->ctf_grapplestate > CTF_GRAPPLE_STATE_FLY) {
        // pull player toward grapple
        // this causes icky stuff with prediction, we need to extend
        // the prediction layer to include two new fields in the player
        // move stuff: a point and a velocity.  The client should add
        // that velociy in the direction of the point
        vec3_t forward, up;

        AngleVectors(self->owner->client->v_angle, forward, NULL, up);
        VectorCopy(self->owner->s.origin, v);
        v[2] += self->owner->viewheight;
        VectorSubtract(self->s.origin, v, hookdir);

        vlen = VectorLength(hookdir);

        if (self->owner->client->ctf_grapplestate == CTF_GRAPPLE_STATE_PULL &&
            vlen < 64) {
            float volume = 1.0f;

            if (self->owner->client->silencer_shots)
                volume = 0.2f;

            self->owner->client->ps.pmove.pm_flags |= PMF_NO_PREDICTION;
            gi.sound(self->owner, CHAN_RELIABLE + CHAN_WEAPON, gi.soundindex("weapons/grapple/grhang.wav"), volume, ATTN_NORM, 0);
            self->owner->client->ctf_grapplestate = CTF_GRAPPLE_STATE_HANG;
        }

        if (IG_HookPull(self, hookdir, vlen))   // IG: hook styles (LMCTF's pull)
            return;
        VectorNormalize(hookdir);
        VectorScale(hookdir, CTF_GRAPPLE_PULL_SPEED, hookdir);
        VectorCopy(hookdir, self->owner->velocity);
        SV_AddGravity(self->owner);
    }
}

void CTFFireGrapple(edict_t *self, vec3_t start, vec3_t dir, int damage, int speed, int effect)
{
    edict_t *grapple;
    trace_t tr;

    VectorNormalize(dir);

    grapple = G_Spawn();
    VectorCopy(start, grapple->s.origin);
    VectorCopy(start, grapple->s.old_origin);
    vectoangles(dir, grapple->s.angles);
    VectorScale(dir, speed, grapple->velocity);
    grapple->movetype = MOVETYPE_FLYMISSILE;
    grapple->clipmask = MASK_SHOT;
    grapple->solid = SOLID_BBOX;
    grapple->s.effects |= effect;
    VectorClear(grapple->mins);
    VectorClear(grapple->maxs);
    grapple->s.modelindex = gi.modelindex("models/weapons/grapple/hook/tris.md2");
//  grapple->s.sound = gi.soundindex ("misc/lasfly.wav");
    grapple->owner = self;
    grapple->touch = CTFGrappleTouch;
//  grapple->nextthink = level.framenum + 1;
//  grapple->think = CTFGrappleThink;
    grapple->dmg = damage;
    self->client->ctf_grapple = grapple;
    self->client->ctf_grapplestate = CTF_GRAPPLE_STATE_FLY; // we're firing, not on hook
    gi.linkentity(grapple);
    IG_HookLook(grapple);   // IG: LMCTF hook model
    IG_HookHand(grapple);   // IG: the hand in old_origin, for the bots

    tr = gi.trace(self->s.origin, NULL, NULL, grapple->s.origin, grapple, MASK_SHOT);
    if (tr.fraction < 1.0f) {
        VectorMA(grapple->s.origin, -10, dir, grapple->s.origin);
        grapple->touch(grapple, tr.ent, NULL, NULL);
    }
}

void CTFGrappleFire(edict_t *ent, const vec3_t g_offset, int damage, int effect)
{
    vec3_t  forward, right;
    vec3_t  start;
    vec3_t  offset;
    float volume = 1.0f;

    // One hook a player, flying or attached.  Threewave refused only
    // `ctf_grapplestate > FLY`, and FLY is both "no hook" and "a hook in the
    // air", so a second fire while the first flew -- another `hookon`, which
    // clears FIRED, or +attack with +hook and the Grapple in hand -- took the
    // pointer and orphaned the first hook with no think: one edict a command
    // until ED_Alloc ran out and killed the server.  CTFOwnsGrapple, not the
    // bare pointer, so a hook a mover freed refuses nothing after it
    // (R-CTF-11).
    if (CTFOwnsGrapple(ent))
        return; // it's already out

    AngleVectors(ent->client->v_angle, forward, right, NULL);
//  VectorSet(offset, 24, 16, ent->viewheight-8+2);
    VectorSet(offset, 24, 8, ent->viewheight - 8 + 2);
    VectorAdd(offset, g_offset, offset);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -1;

    if (ent->client->silencer_shots)
        volume = 0.2f;

    if (!IG_HookFireSound(ent, volume))   // IG: LMCTF fire sound (CTF-PLAN.md step 3)
        gi.sound(ent, CHAN_RELIABLE + CHAN_WEAPON, gi.soundindex("weapons/grapple/grfire.wav"), volume, ATTN_NORM, 0);
    CTFFireGrapple(ent, start, forward, IG_HookInitDamage(damage), IG_HookFlySpeed(CTF_GRAPPLE_SPEED), effect);   // IG: hook styles

#if 0
    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_BLASTER);
    gi.multicast(ent->s.origin, MULTICAST_PVS);
#endif

    PlayerNoise(ent, start, PNOISE_WEAPON);
}

// The offhand hook, as 1999 shipped it.  Fired from ClientThink rather
// than from a weapon think, so it costs no weapon slot and does not interrupt
// whatever the player is holding.  The FIRED bit is what makes `+hook` a hold
// rather than a machine gun: one grapple per press.
void CTFHook_Fire(edict_t *ent)
{
    if (ent->client->ctf_hookstate & CTF_HOOK_STATE_FIRED)
        return;
    CTFGrappleFire(ent, vec3_origin, 10, 0);
    ent->client->ctf_hookstate |= CTF_HOOK_STATE_FIRED;
}

// Neither an observer nor a corpse fires it.
//
// 1999's guard asks `ent->solid != SOLID_NOT`, and the note that used to stand here
// said that also excluded a dead player.  IT DOES not, in this tree or in that
// one: player_die leaves `self->solid` alone -- the assignment is commented out
// in id's own source -- so a corpse is still SOLID_BBOX and `+hook` on the
// respawn screen fired a grapple out of the body and winched it around the map.
// So the two questions are asked separately: G_IsObserver() because "watching
// rather than playing" has three spellings in this library, and
// `deadflag` because being dead has one and the donor's proxy for it was
// wrong.
static bool CTFHookAllowed(edict_t *ent)
{
    return ctf_hook->value && !G_IsObserver(ent) && !ent->deadflag;
}

void CTFHook_f(edict_t *ent)
{
    if (!CTFHookAllowed(ent))
        return;
    ent->client->ctf_hookstate = CTF_HOOK_STATE_ON;
}

void CTFUnhook_f(edict_t *ent)
{
    if (!ctf_hook->value)
        return;
    if (ent->client->ctf_hookstate & CTF_HOOK_STATE_ON)
        ent->client->ctf_hookstate |= CTF_HOOK_STATE_TURNOFF;
}

// CTFHookIsOffhand() was here.  It had no callers -- the weapon code its
// comment named asks `ctf_hook` directly and so does bl_main.c's libvar push --
// and a predicate nothing consults is a second answer waiting to disagree with
// the first.  CTFHookAllowed() above is the one this file needed.

// Called every frame from ClientThink for a client with the hook out.
void CTFHookThink(edict_t *ent)
{
    // The same guard as CTFHook_f, because the latch outlives the frame that
    // set it: a player who presses `+hook` and dies in the same tick, or who
    // types `observer` with the key held, arrives here with ON set and no
    // FIRED, and the fire below would then come out of a corpse or a spectator.
    if (!CTFHookAllowed(ent))
        return;
    if (ent->client->ctf_hookstate & CTF_HOOK_STATE_ON)
        CTFHook_Fire(ent);
}

void CTFWeapon_Grapple_Fire(edict_t *ent)
{
    int     damage;

    damage = 10;
    CTFGrappleFire(ent, vec3_origin, damage, 0);
    ent->client->ps.gunframe++;
}

void CTFWeapon_Grapple(edict_t *ent)
{
    static const int  pause_frames[]  = {10, 18, 27, 0};
    static const int  fire_frames[]   = {6, 0};
    int prevstate;

    // if the the attack button is still down, stay in the firing frame
    //
    // The hold asks CTFOwnsGrapple and the release goes through
    // CTFPlayerResetGrapple, which asks it too (R-CTF-11).  This also runs
    // from ClientBeginServerFrame, and a client that has sent nothing since a
    // mover freed its hook has had no ClientThink to forget it -- so the bare
    // pointer handed to CTFResetGrapple freed whatever had been spawned into
    // that slot since.
    if ((ent->client->buttons & BUTTON_ATTACK) &&
        ent->client->weaponstate == WEAPON_FIRING &&
        CTFOwnsGrapple(ent))
        ent->client->ps.gunframe = 9;

    if (!(ent->client->buttons & BUTTON_ATTACK) &&
        ent->client->ctf_grapple) {
        CTFPlayerResetGrapple(ent);
        if (ent->client->weaponstate == WEAPON_FIRING)
            ent->client->weaponstate = WEAPON_READY;
    }

    if (ent->client->newweapon &&
        ent->client->ctf_grapplestate > CTF_GRAPPLE_STATE_FLY &&
        ent->client->weaponstate == WEAPON_FIRING) {
        // he wants to change weapons while grappled
        ent->client->weaponstate = WEAPON_DROPPING;
        ent->client->ps.gunframe = 32;
    }

    prevstate = ent->client->weaponstate;
    Weapon_Generic(ent, 5, 9, 31, 36, pause_frames, fire_frames,
                   CTFWeapon_Grapple_Fire);

    // if we just switched back to grapple, immediately go to fire frame
    if (prevstate == WEAPON_ACTIVATING &&
        ent->client->weaponstate == WEAPON_READY &&
        ent->client->ctf_grapplestate > CTF_GRAPPLE_STATE_FLY) {
        if (!(ent->client->buttons & BUTTON_ATTACK))
            ent->client->ps.gunframe = 9;
        else
            ent->client->ps.gunframe = 5;
        ent->client->weaponstate = WEAPON_FIRING;
    }
}

void CTFTeam_f(edict_t *ent)
{
    char *t, *s;
    int desired_team;

    t = gi.args();
    if (!*t) {
        gi.cprintf(ent, PRINT_HIGH, "You are on the %s team.\n",
                   CTFTeamName(ent->client->resp.ctf_team));
        return;
    }

    if (ctfgame.match > MATCH_SETUP) {
        gi.cprintf(ent, PRINT_HIGH, "Can't change teams in a match.\n");
        return;
    }

    if (Q_stricmp(t, "red") == 0)
        desired_team = CTF_TEAM1;
    else if (Q_stricmp(t, "blue") == 0)
        desired_team = CTF_TEAM2;
    else {
        gi.cprintf(ent, PRINT_HIGH, "Unknown team %s.\n", t);
        return;
    }

    if (ent->client->resp.ctf_team == desired_team) {
        gi.cprintf(ent, PRINT_HIGH, "You are already on the %s team.\n",
                   CTFTeamName(ent->client->resp.ctf_team));
        return;
    }

////
    // Every flag but SVF_BOT, the game's word to the engine that this client
    // is a bot (BotSetSvFlags), which is set when a bot is made and next at the
    // following map's BotSpawn -- so a team change made the bot a person to
    // the engine for the rest of the level.  q2pro does not read the flag yet,
    // so this keeps the statement true rather than changing play.  Here and
    // at Threewave's three other resets.
    ent->svflags &= SVF_BOT;
    ent->flags &= ~FL_GODMODE;
    ent->client->resp.ctf_team = desired_team;
    ent->client->resp.ctf_state = 0;
    s = Info_ValueForKey(ent->client->pers.userinfo, "skin");
    CTFAssignSkin(ent, s);

    if (ent->solid == SOLID_NOT) { // spectator
        PutClientInServer(ent);
        // add a teleportation effect
        ent->s.event = EV_PLAYER_TELEPORT;
        // hold in place briefly
        ent->client->ps.pmove.pm_flags = PMF_TIME_TELEPORT;
        ent->client->ps.pmove.pm_time = 112 >> PM_TIME_SHIFT;
        gi.bprintf(PRINT_HIGH, "%s joined the %s team.\n",
                   ent->client->pers.netname, CTFTeamName(desired_team));
        return;
    }

    ent->health = 0;
    vec3_t zero = { 0 };
    player_die(ent, ent, ent, 100000, zero);
    // don't even bother waiting for death frames
    ent->deadflag = DEAD_DEAD;
    respawn(ent);

    ent->client->resp.score = 0;

    gi.bprintf(PRINT_HIGH, "%s changed to the %s team.\n",
               ent->client->pers.netname, CTFTeamName(desired_team));
}

// Ground Zero's dogtag, on the only board that can show one.  Tag runs under
// `ctf` alone (G_UsesRogueGameRules), whose board is this one, so the call in
// DeathmatchScoreboardMessage was never reached.  Asked as that board asks
// it, minus the "you" and "your killer" plates Threewave's board does without
// (it marks the viewer's own row itself), and drawn where that board draws
// it: its top-left at the start of the player's text.  It is 128x32 and a row
// here is 8 tall, so it backs this row and the three below it; it goes into
// the row's own entry ahead of the row, so it costs that row's budget and
// every row drawn after it stays on top.
static void CTFScoreboardDogTag(char *entry, size_t size, edict_t *cl_ent,
                                edict_t *killer, int x, int y)
{
    char *tag = NULL;

    if (G_UsesRogueGameRules() && DMGame.DogTag)
        DMGame.DogTag(cl_ent, killer, &tag);
    if (tag)
        Q_snprintf(entry + strlen(entry), size - strlen(entry),
                   "xv %d yv %d picn %s ", x, y, tag);
}

/*
==================
CTFScoreboardMessage
==================
*/
void CTFScoreboardMessage(edict_t *ent, edict_t *killer)
{
    char    entry[1024];
    char    string[1400];
    int     len;
    int     i, j, k, n;
    int     sorted[2][MAX_CLIENTS];
    int     sortedscores[2][MAX_CLIENTS];
    int     score, total[2], totalscore[2];
    int     last[2];
    gclient_t   *cl;
    edict_t     *cl_ent;
    int team;
    int maxsize = 1000;

    // sort the clients by team and score
    total[0] = total[1] = 0;
    last[0] = last[1] = 0;
    totalscore[0] = totalscore[1] = 0;
    for (i = 0; i < game.maxclients; i++) {
        cl_ent = g_edicts + 1 + i;
        if (!cl_ent->inuse)
            continue;
        if (game.clients[i].resp.ctf_team == CTF_TEAM1)
            team = 0;
        else if (game.clients[i].resp.ctf_team == CTF_TEAM2)
            team = 1;
        else
            continue; // unknown team?

        score = game.clients[i].resp.score;
        for (j = 0; j < total[team]; j++) {
            if (score > sortedscores[team][j])
                break;
        }
        for (k = total[team]; k > j; k--) {
            sorted[team][k] = sorted[team][k - 1];
            sortedscores[team][k] = sortedscores[team][k - 1];
        }
        sorted[team][j] = i;
        sortedscores[team][j] = score;
        totalscore[team] += score;
        total[team]++;
    }

    // print level name and exit rules
    // add the clients in sorted order
    *string = 0;
    len = 0;

    // team one
    // The two team headers and the two capture counts, by slot id rather than by
    // literal number.  The slot map is not only about the statusbar: a layout reads
    // stats[] by number too, and Threewave wrote 18, 20, 24 and 25 in here as
    // literals -- a second place where CTF's numbering lived, and the one the
    // slot audit would have kept reporting.
    Q_snprintf(string, maxsize,
               "if %d xv 8 yv 8 pic %d endif "
               "xv 40 yv 28 string \"%4d/%-3d\" "
               "xv 98 yv 12 num 2 %d "
               "if %d xv 168 yv 8 pic %d endif "
               "xv 200 yv 28 string \"%4d/%-3d\" "
               "xv 256 yv 12 num 2 %d ",
               G_Stat(SID_CTF_TEAM1_HEADER), G_Stat(SID_CTF_TEAM1_HEADER),
               totalscore[0], total[0],
               G_Stat(SID_CTF_TEAM1_CAPS),
               G_Stat(SID_CTF_TEAM2_HEADER), G_Stat(SID_CTF_TEAM2_HEADER),
               totalscore[1], total[1],
               G_Stat(SID_CTF_TEAM2_CAPS));
    len = strlen(string);

    for (i = 0; i < 16; i++) {
        if (i >= total[0] && i >= total[1])
            break; // we're done

#if 0 //ndef NEW_SCORE
        // set up y
        Q_snprintf(entry, sizeof(entry), "yv %d ", 42 + i * 8);
        if (maxsize - len > strlen(entry)) {
            Q_strlcat(string, entry, sizeof(string));
            len = strlen(string);
        }
#else
        *entry = 0;
#endif

        // left side
        if (i < total[0]) {
            cl = &game.clients[sorted[0][i]];
            cl_ent = g_edicts + 1 + sorted[0][i];

            CTFScoreboardDogTag(entry, sizeof(entry), cl_ent, killer, 0, 42 + i * 8);
#if 0 //ndef NEW_SCORE
            Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                       "xv 0 %s \"%3d %3d %-12.12s\" ",
                       (cl_ent == ent) ? "string2" : "string",
                       cl->resp.score,
                       (cl->ping > 999) ? 999 : cl->ping,
                       cl->pers.netname);

            if (cl_ent->client->pers.inventory[ITEM_INDEX(flag2_item)])
                Q_strlcat(entry, "xv 56 picn sbfctf2 ", sizeof(entry));
#else
            Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                       "ctf 0 %d %d %d %d ",
                       42 + i * 8,
                       sorted[0][i],
                       cl->resp.score,
                       cl->ping > 999 ? 999 : cl->ping);

            if (cl_ent->client->pers.inventory[ITEM_INDEX(flag2_item)])
                Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                           "xv 56 yv %d picn sbfctf2 ", 42 + i * 8);
#endif

            if (maxsize - len > strlen(entry)) {
                Q_strlcat(string, entry, sizeof(string));
                len = strlen(string);
                last[0] = i;
            }
        }

        // right side
        if (i < total[1]) {
            cl = &game.clients[sorted[1][i]];
            cl_ent = g_edicts + 1 + sorted[1][i];

            // A fresh entry.  The left side's is in the string already, and
            // appended again with this one it drew that row twice and charged
            // it to the budget twice -- the spectator rows' defect, below.
            *entry = 0;
            CTFScoreboardDogTag(entry, sizeof(entry), cl_ent, killer, 160, 42 + i * 8);
#if 0 //ndef NEW_SCORE
            Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                       "xv 160 %s \"%3d %3d %-12.12s\" ",
                       (cl_ent == ent) ? "string2" : "string",
                       cl->resp.score,
                       (cl->ping > 999) ? 999 : cl->ping,
                       cl->pers.netname);

            if (cl_ent->client->pers.inventory[ITEM_INDEX(flag1_item)])
                Q_strlcat(entry, "xv 216 picn sbfctf1 ", sizeof(entry));

#else

            Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                       "ctf 160 %d %d %d %d ",
                       42 + i * 8,
                       sorted[1][i],
                       cl->resp.score,
                       cl->ping > 999 ? 999 : cl->ping);

            if (cl_ent->client->pers.inventory[ITEM_INDEX(flag1_item)])
                Q_snprintf(entry + strlen(entry), sizeof(entry) - strlen(entry),
                           "xv 216 yv %d picn sbfctf1 ", 42 + i * 8);
#endif
            if (maxsize - len > strlen(entry)) {
                Q_strlcat(string, entry, sizeof(string));
                len = strlen(string);
                last[1] = i;
            }
        }
    }

    // put in spectators if we have enough room
    if (last[0] > last[1])
        j = last[0];
    else
        j = last[1];
    j = (j + 2) * 8 + 42;

    k = n = 0;
    if (maxsize - len > 50) {
        for (i = 0; i < game.maxclients; i++) {
            cl_ent = g_edicts + 1 + i;
            cl = &game.clients[i];
            if (!cl_ent->inuse ||
                cl_ent->solid != SOLID_NOT ||
                cl_ent->client->resp.ctf_team != CTF_NOTEAM)
                continue;

            if (!k) {
                k = 1;
                Q_snprintf(entry, sizeof(entry),
                           "xv 0 yv %d string2 \"Spectators\" ", j);
                Q_strlcat(string, entry, sizeof(string));
                len = strlen(string);
                j += 8;
            }

            // Written at the start of `entry`, not appended to it.  Threewave
            // appended, so each spectator's entry carried the header and every
            // spectator before it: the header was drawn twice, the cost grew
            // with the square of the count, and the budget ran out after a
            // handful of spectators.
            Q_snprintf(entry, sizeof(entry),
                       "ctf %d %d %d %d %d ",
                       (n & 1) ? 160 : 0, // x
                       j, // y
                       i, // playernum
                       cl->resp.score,
                       cl->ping > 999 ? 999 : cl->ping);
            if (maxsize - len > strlen(entry)) {
                Q_strlcat(string, entry, sizeof(string));
                len = strlen(string);
            }

            if (n & 1)
                j += 8;
            n++;
        }
    }

    if (total[0] - last[0] > 1) // couldn't fit everyone
        Q_snprintf(string + strlen(string), sizeof(string) - strlen(string),
                   "xv 8 yv %d string \"..and %d more\" ",
                   42 + (last[0] + 1) * 8, total[0] - last[0] - 1);
    if (total[1] - last[1] > 1) // couldn't fit everyone
        Q_snprintf(string + strlen(string), sizeof(string) - strlen(string),
                   "xv 168 yv %d string \"..and %d more\" ",
                   42 + (last[1] + 1) * 8, total[1] - last[1] - 1);

    gi.WriteByte(svc_layout);
    gi.WriteString(string);
}

/*------------------------------------------------------------------------*/
/* TECH                                                                   */
/*------------------------------------------------------------------------*/

void CTFHasTech(edict_t *who)
{
    if (level.time - who->client->ctf_lasttechmsg > 2) {
        gi.centerprintf(who, "You already have a TECH powerup.");
        who->client->ctf_lasttechmsg = level.time;
    }
}

const gitem_t   *CTFWhat_Tech(edict_t *ent)
{
    const gitem_t   *tech;
    int i;

    i = 0;
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            ent->client->pers.inventory[ITEM_INDEX(tech)]) {
            return tech;
        }
        i++;
    }
    return NULL;
}

bool CTFPickup_Tech(edict_t *ent, edict_t *other)
{
    const gitem_t   *tech;
    int i;

    i = 0;
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            other->client->pers.inventory[ITEM_INDEX(tech)]) {
            CTFHasTech(other);
            return false; // has this one
        }
        i++;
    }

    // client only gets one tech
    other->client->pers.inventory[ITEM_INDEX(ent->item)]++;
    other->client->ctf_regentime = level.time;
    return true;
}

static void SpawnTech(const gitem_t *item, edict_t *spot);

static edict_t *FindTechSpawn(void)
{
    edict_t *spot = NULL;
    int i = Q_rand_uniform(16);

    while (i--)
        spot = G_Find(spot, FOFS(classname), "info_player_deathmatch");
    if (!spot)
        spot = G_Find(spot, FOFS(classname), "info_player_deathmatch");
    return spot;
}

void TechThink(edict_t *tech)
{
    edict_t *spot;

    if ((spot = FindTechSpawn()) != NULL) {
        SpawnTech(tech->item, spot);
        G_FreeEdict(tech);
    } else {
        tech->nextthink = level.framenum + CTF_TECH_TIMEOUT * BASE_FRAMERATE;
        tech->think = TechThink;
    }
}

void CTFDrop_Tech(edict_t *ent, const gitem_t *item)
{
    edict_t *tech;

    tech = Drop_Item(ent, item);
    tech->nextthink = level.framenum + CTF_TECH_TIMEOUT * BASE_FRAMERATE;
    tech->think = TechThink;
    ent->client->pers.inventory[ITEM_INDEX(item)] = 0;
}

void CTFDeadDropTech(edict_t *ent)
{
    const gitem_t   *tech;
    edict_t *dropped;
    int i;

    i = 0;
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            ent->client->pers.inventory[ITEM_INDEX(tech)]) {
            dropped = Drop_Item(ent, tech);
            // hack the velocity to make it bounce random
            dropped->velocity[0] = (Q_rand_uniform(600)) - 300;
            dropped->velocity[1] = (Q_rand_uniform(600)) - 300;
            dropped->nextthink = level.framenum + CTF_TECH_TIMEOUT * BASE_FRAMERATE;
            dropped->think = TechThink;
            dropped->owner = NULL;
            ent->client->pers.inventory[ITEM_INDEX(tech)] = 0;
        }
        i++;
    }
}

static void SpawnTech(const gitem_t *item, edict_t *spot)
{
    edict_t *ent;
    vec3_t  forward, right;
    vec3_t  angles;

    ent = G_Spawn();

    ent->classname = item->classname;
    ent->item = item;
    ent->spawnflags = DROPPED_ITEM;
    ent->s.effects = item->world_model_flags;
    ent->s.renderfx = RF_GLOW;
    VectorSet(ent->mins, -15, -15, -15);
    VectorSet(ent->maxs, 15, 15, 15);
    gi.setmodel(ent, ent->item->world_model);
    ent->solid = SOLID_TRIGGER;
    ent->movetype = MOVETYPE_TOSS;
    ent->touch = Touch_Item;
    ent->owner = ent;

    angles[0] = 0;
    angles[1] = Q_rand_uniform(360);
    angles[2] = 0;

    AngleVectors(angles, forward, right, NULL);
    VectorCopy(spot->s.origin, ent->s.origin);
    ent->s.origin[2] += 16;
    VectorScale(forward, 100, ent->velocity);
    ent->velocity[2] = 300;

    ent->nextthink = level.framenum + CTF_TECH_TIMEOUT * BASE_FRAMERATE;
    ent->think = TechThink;

    gi.linkentity(ent);
}

void SpawnTechs(edict_t *ent)
{
    const gitem_t   *tech;
    edict_t *spot;
    int i;

    i = 0;
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            (spot = FindTechSpawn()) != NULL)
            SpawnTech(tech, spot);
        i++;
    }
    if (ent)
        G_FreeEdict(ent);
}

// frees the passed edict!
void CTFRespawnTech(edict_t *ent)
{
    edict_t *spot;

    if ((spot = FindTechSpawn()) != NULL)
        SpawnTech(ent->item, spot);
    G_FreeEdict(ent);
}

void CTFSetupTechSpawn(void)
{
    edict_t *ent;

    if (((int)dmflags->value & DF_CTF_NO_TECH))
        return;

    ent = G_Spawn();
    ent->nextthink = level.framenum + 2 * BASE_FRAMERATE;
    ent->think = SpawnTechs;
}

void CTFResetTech(void)
{
    edict_t *ent;
    int i;

    for (ent = g_edicts + 1, i = 1; i < globals.num_edicts; i++, ent++) {
        if (ent->inuse)
            if (ent->item && (ent->item->flags & IT_TECH))
                G_FreeEdict(ent);
    }

    // The reset respawns the techs only where a level start would have spawned
    // them: CTFSetupTechSpawn asks DF_CTF_NO_TECH and Threewave's reset did
    // not, so every match vote, admin reset and setup timeout put all four into
    // a no-tech server -- while the `runes` modifier and the brain's libvar
    // still said there were none (R-CTF-1).
    if (!((int)dmflags->value & DF_CTF_NO_TECH))
        SpawnTechs(NULL);
}

int CTFApplyResistance(edict_t *ent, int dmg)
{
    static const gitem_t *tech = NULL;
    float volume = 1.0f;

    if (ent->client && ent->client->silencer_shots)
        volume = 0.2f;

    if (!tech)
        tech = FindItemByClassname("item_tech1");
    if (dmg && tech && ent->client && ent->client->pers.inventory[ITEM_INDEX(tech)]) {
        // make noise
        gi.sound(ent, CHAN_VOICE, gi.soundindex("ctf/tech1.wav"), volume, ATTN_NORM, 0);
        return dmg / 2;
    }
    return dmg;
}

int CTFApplyStrength(edict_t *ent, int dmg)
{
    static const gitem_t *tech = NULL;

    if (!tech)
        tech = FindItemByClassname("item_tech2");
    if (dmg && tech && ent->client && ent->client->pers.inventory[ITEM_INDEX(tech)]) {
        return dmg * 2;
    }
    return dmg;
}

bool CTFApplyStrengthSound(edict_t *ent)
{
    static const gitem_t *tech = NULL;
    float volume = 1.0f;

    if (ent->client && ent->client->silencer_shots)
        volume = 0.2f;

    if (!tech)
        tech = FindItemByClassname("item_tech2");
    if (tech && ent->client &&
        ent->client->pers.inventory[ITEM_INDEX(tech)]) {
        if (ent->client->ctf_techsndtime < level.time) {
            ent->client->ctf_techsndtime = level.time + 1;
            if (ent->client->quad_framenum > level.framenum)
                gi.sound(ent, CHAN_VOICE, gi.soundindex("ctf/tech2x.wav"), volume, ATTN_NORM, 0);
            else
                gi.sound(ent, CHAN_VOICE, gi.soundindex("ctf/tech2.wav"), volume, ATTN_NORM, 0);
        }
        return true;
    }
    return false;
}

bool CTFApplyHaste(edict_t *ent)
{
    static const gitem_t *tech = NULL;

    if (!tech)
        tech = FindItemByClassname("item_tech3");
    if (tech && ent->client &&
        ent->client->pers.inventory[ITEM_INDEX(tech)])
        return true;
    return false;
}

void CTFApplyHasteSound(edict_t *ent)
{
    static const gitem_t *tech = NULL;
    float volume = 1.0f;

    if (ent->client && ent->client->silencer_shots)
        volume = 0.2f;

    if (!tech)
        tech = FindItemByClassname("item_tech3");
    if (tech && ent->client &&
        ent->client->pers.inventory[ITEM_INDEX(tech)] &&
        ent->client->ctf_techsndtime < level.time) {
        ent->client->ctf_techsndtime = level.time + 1;
        gi.sound(ent, CHAN_VOICE, gi.soundindex("ctf/tech3.wav"), volume, ATTN_NORM, 0);
    }
}

void CTFApplyRegeneration(edict_t *ent)
{
    static const gitem_t *tech = NULL;
    bool noise = false;
    gclient_t *client;
    int index;
    float volume = 1.0f;

    client = ent->client;
    if (!client)
        return;

    if (ent->client->silencer_shots)
        volume = 0.2f;

    if (!tech)
        tech = FindItemByClassname("item_tech4");
    if (tech && client->pers.inventory[ITEM_INDEX(tech)]) {
        if (client->ctf_regentime < level.time) {
            client->ctf_regentime = level.time;
            if (ent->health < 150) {
                ent->health += 5;
                if (ent->health > 150)
                    ent->health = 150;
                client->ctf_regentime += 0.5f;
                noise = true;
            }
            index = ArmorIndex(ent);
            if (index && client->pers.inventory[index] < 150) {
                client->pers.inventory[index] += 5;
                if (client->pers.inventory[index] > 150)
                    client->pers.inventory[index] = 150;
                client->ctf_regentime += 0.5f;
                noise = true;
            }
        }
        if (noise && ent->client->ctf_techsndtime < level.time) {
            ent->client->ctf_techsndtime = level.time + 1;
            gi.sound(ent, CHAN_VOICE, gi.soundindex("ctf/tech4.wav"), volume, ATTN_NORM, 0);
        }
    }
}

bool CTFHasRegeneration(edict_t *ent)
{
    static const gitem_t *tech = NULL;

    if (!tech)
        tech = FindItemByClassname("item_tech4");
    if (tech && ent->client &&
        ent->client->pers.inventory[ITEM_INDEX(tech)])
        return true;
    return false;
}

/*
======================================================================

SAY_TEAM

======================================================================
*/

// This array is in 'importance order', it indicates what items are
// more important when reporting their names.
struct {
    char *classname;
    int priority;
} loc_names[] = {
    {   "item_flag_team1",          1 },
    {   "item_flag_team2",          1 },
    {   "item_quad",                2 },
    {   "item_invulnerability",     2 },
    {   "weapon_bfg",               3 },
    {   "weapon_railgun",           4 },
    {   "weapon_rocketlauncher",    4 },
    {   "weapon_hyperblaster",      4 },
    {   "weapon_chaingun",          4 },
    {   "weapon_grenadelauncher",   4 },
    {   "weapon_machinegun",        4 },
    {   "weapon_supershotgun",      4 },
    {   "weapon_shotgun",           4 },
    {   "item_power_screen",        5 },
    {   "item_power_shield",        5 },
    {   "item_armor_body",          6 },
    {   "item_armor_combat",        6 },
    {   "item_armor_jacket",        6 },
    // The content layers' weapons, at the same priority Threewave gives
    // baseq2's, so `say_team %l` can say "near the Ion Ripper" on a map that has
    // one.  Both content layers are valid under ctf, and this table decides
    // what a player is able to describe -- an omission here is a location a
    // team-mate is told is somewhere else.
    {   "weapon_disintegrator",     3 },    // with the BFG: ends fights
    {   "weapon_phalanx",           4 },
    {   "weapon_plasmabeam",        4 },
    {   "weapon_proxlauncher",      4 },
    {   "weapon_boomer",            4 },
    {   "weapon_etf_rifle",         4 },
    {   "weapon_chainfist",         4 },
    {   "item_quadfire",            2 },    // with the other powerups
    {   "item_double",              2 },
    {   "item_sphere_vengeance",    2 },
    {   "item_sphere_hunter",       2 },
    {   "item_sphere_defender",     2 },
    {   "item_ir_goggles",          7 },
    {   "item_silencer",            7 },
    {   "item_breather",            7 },
    {   "item_enviro",              7 },
    {   "item_adrenaline",          7 },
    {   "item_bandolier",           8 },
    {   "item_pack",                8 },
    { NULL, 0 }
};

static void CTFSay_Team_Location(edict_t *who, char *buf, size_t size)
{
    edict_t *what = NULL;
    edict_t *hot = NULL;
    float hotdist = 999999, newdist;
    vec3_t v;
    int hotindex = 999;
    int i;
    const gitem_t   *item;
    int nearteam = -1;
    edict_t *flag1, *flag2;
    bool hotsee = false;
    bool cansee;

    while ((what = loc_findradius(what, who->s.origin, 1024)) != NULL) {
        // find what in loc_classnames
        for (i = 0; loc_names[i].classname; i++)
            if (strcmp(what->classname, loc_names[i].classname) == 0)
                break;
        if (!loc_names[i].classname)
            continue;
        // something we can see get priority over something we can't
        cansee = loc_CanSee(what, who);
        if (cansee && !hotsee) {
            hotsee = true;
            hotindex = loc_names[i].priority;
            hot = what;
            VectorSubtract(what->s.origin, who->s.origin, v);
            hotdist = VectorLength(v);
            continue;
        }
        // if we can't see this, but we have something we can see, skip it
        if (hotsee && !cansee)
            continue;
        if (hotsee && hotindex < loc_names[i].priority)
            continue;
        VectorSubtract(what->s.origin, who->s.origin, v);
        newdist = VectorLength(v);
        // `hotindex` holds a PRIORITY, as the first-sighting arm above stores
        // it and both tests compare it.  Threewave stored the table index here
        // -- 0 to 36, against priorities of 1 to 8 -- so after one such
        // replacement any visible item displaced the hot one, and roughly the
        // last one seen won rather than the most important.
        if (newdist < hotdist ||
            (cansee && loc_names[i].priority < hotindex)) {
            hot = what;
            hotdist = newdist;
            hotindex = loc_names[i].priority;
            hotsee = loc_CanSee(hot, who);
        }
    }

    if (!hot) {
        Q_strlcpy(buf, "nowhere", size);
        return;
    }

    // we now have the closest item
    // see if there's more than one in the map, if so
    // we need to determine what team is closest
    what = NULL;
    while ((what = G_Find(what, FOFS(classname), hot->classname)) != NULL) {
        if (what == hot)
            continue;
        // if we are here, there is more than one, find out if hot
        // is closer to red flag or blue flag
        if ((flag1 = G_Find(NULL, FOFS(classname), "item_flag_team1")) != NULL &&
            (flag2 = G_Find(NULL, FOFS(classname), "item_flag_team2")) != NULL) {
            VectorSubtract(hot->s.origin, flag1->s.origin, v);
            hotdist = VectorLength(v);
            VectorSubtract(hot->s.origin, flag2->s.origin, v);
            newdist = VectorLength(v);
            if (hotdist < newdist)
                nearteam = CTF_TEAM1;
            else if (hotdist > newdist)
                nearteam = CTF_TEAM2;
        }
        break;
    }

    if ((item = FindItemByClassname(hot->classname)) == NULL) {
        Q_strlcpy(buf, "nowhere", size);
        return;
    }

    // in water?
    if (who->waterlevel)
        Q_strlcpy(buf, "in the water ", size);
    else
        *buf = 0;

    // near or above
    VectorSubtract(who->s.origin, hot->s.origin, v);
    if (fabs(v[2]) > fabs(v[0]) && fabs(v[2]) > fabs(v[1]))
        if (v[2] > 0)
            Q_strlcat(buf, "above ", size);
        else
            Q_strlcat(buf, "below ", size);
    else
        Q_strlcat(buf, "near ", size);

    if (nearteam == CTF_TEAM1)
        Q_strlcat(buf, "the red ", size);
    else if (nearteam == CTF_TEAM2)
        Q_strlcat(buf, "the blue ", size);
    else
        Q_strlcat(buf, "the ", size);

    Q_strlcat(buf, item->pickup_name, size);
}

static void CTFSay_Team_Armor(edict_t *who, char *buf, size_t size)
{
    const gitem_t   *item;
    int         index, cells;
    int         power_armor_type;

    *buf = 0;

    power_armor_type = PowerArmorType(who);
    if (power_armor_type) {
        cells = who->client->pers.inventory[ITEM_INDEX(FindItem("cells"))];
        if (cells)
            Q_snprintf(buf + strlen(buf), size - strlen(buf), "%s with %i cells ",
                       (power_armor_type == POWER_ARMOR_SCREEN) ?
                       "Power Screen" : "Power Shield", cells);
    }

    index = ArmorIndex(who);
    if (index) {
        item = GetItemByIndex(index);
        if (item) {
            if (*buf)
                Q_strlcat(buf, "and ", size);
            Q_snprintf(buf + strlen(buf), size - strlen(buf), "%i units of %s",
                       who->client->pers.inventory[index], item->pickup_name);
        }
    }

    if (!*buf)
        Q_strlcpy(buf, "no armor", size);
}

static void CTFSay_Team_Health(edict_t *who, char *buf, size_t size)
{
    if (who->health <= 0)
        Q_strlcpy(buf, "dead", size);
    else
        Q_snprintf(buf, size, "%i health", who->health);
}

static void CTFSay_Team_Tech(edict_t *who, char *buf, size_t size)
{
    const gitem_t   *tech;
    int i;

    // see if the player has a tech powerup
    i = 0;
    while (tnames[i]) {
        if ((tech = FindItemByClassname(tnames[i])) != NULL &&
            who->client->pers.inventory[ITEM_INDEX(tech)]) {
            Q_snprintf(buf, size, "the %s", tech->pickup_name);
            return;
        }
        i++;
    }
    Q_strlcpy(buf, "no powerup", size);
}

static void CTFSay_Team_Weapon(edict_t *who, char *buf, size_t size)
{
    if (who->client->pers.weapon)
        Q_strlcpy(buf, who->client->pers.weapon->pickup_name, size);
    else
        Q_strlcpy(buf, "none", size);
}

static void CTFSay_Team_Sight(edict_t *who, char *buf, size_t size)
{
    int i;
    edict_t *targ;
    int n = 0;
    char s[1024];
    char s2[1024];

    *s = *s2 = 0;
    for (i = 1; i <= game.maxclients; i++) {
        targ = g_edicts + i;
        if (!targ->inuse ||
            targ == who ||
            !loc_CanSee(targ, who))
            continue;
        if (*s2) {
            if (strlen(s) + strlen(s2) + 3 < sizeof(s)) {
                if (n)
                    Q_strlcat(s, ", ", sizeof(s));
                Q_strlcat(s, s2, sizeof(s));
                *s2 = 0;
            }
            n++;
        }
        Q_strlcpy(s2, targ->client->pers.netname, sizeof(s2));
    }
    if (*s2) {
        if (strlen(s) + strlen(s2) + 6 < sizeof(s)) {
            if (n)
                Q_strlcat(s, " and ", sizeof(s));
            Q_strlcat(s, s2, sizeof(s));
        }
        Q_strlcpy(buf, s, size);
    } else
        Q_strlcpy(buf, "no one", size);
}

void CTFSay_Team(edict_t *who, char *msg)
{
    // 1024, as Threewave had them.  Shrinking these to 256 while
    // CTFSay_Team_Sight still composes into s[1024] and ends with
    // strcpy(buf, s) is a client-reachable stack overflow via `say_team %n`
    // on a server with enough visible players.
    char outmsg[1024];
    char buf[1024];
    int i;
    char *p;
    edict_t *cl_ent;

    if (FloodProtect(who))
        return;

    outmsg[0] = 0;

    if (*msg == '\"') {
        msg[strlen(msg) - 1] = 0;
        msg++;
    }

    for (p = outmsg; *msg && (p - outmsg) < sizeof(outmsg) - 2; msg++) {
        if (*msg == '%') {
            // A `%` that ends the message has no letter after it.  Threewave
            // stepped onto the terminator anyway, the default arm copied it,
            // and the loop's own step then walked past the end of the string
            // into whatever the command buffer held after it.  Dropped, as the
            // default arm drops the `%` of an escape it does not know.
            if (!msg[1])
                break;
            switch (*++msg) {
            case 'l' :
            case 'L' :
                CTFSay_Team_Location(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;
            case 'a' :
            case 'A' :
                CTFSay_Team_Armor(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;
            case 'h' :
            case 'H' :
                CTFSay_Team_Health(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;
            case 't' :
            case 'T' :
                CTFSay_Team_Tech(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;
            case 'w' :
            case 'W' :
                CTFSay_Team_Weapon(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;

            case 'n' :
            case 'N' :
                CTFSay_Team_Sight(who, buf, sizeof(buf));
                if (strlen(buf) + (p - outmsg) < sizeof(outmsg) - 2) {
                    Q_strlcpy(p, buf, sizeof(outmsg) - (p - outmsg));
                    p += strlen(p);
                }
                break;

            default :
                *p++ = *msg;
            }
        } else
            *p++ = *msg;
    }
    *p = 0;

    for (i = 0; i < game.maxclients; i++) {
        cl_ent = g_edicts + 1 + i;
        if (!cl_ent->inuse)
            continue;
        if (cl_ent->client->resp.ctf_team == who->client->resp.ctf_team)
            gi.cprintf(cl_ent, PRINT_CHAT, "(%s): %s\n",
                       who->client->pers.netname, outmsg);
    }
}

/*-----------------------------------------------------------------------*/
/*QUAKED misc_ctf_banner (1 .5 0) (-4 -64 0) (4 64 248) TEAM2
The origin is the bottom of the banner.
The banner is 248 tall.
*/
void misc_ctf_banner_think(edict_t *ent)
{
    ent->s.frame = (ent->s.frame + 1) % 16;
    ent->nextthink = level.framenum + 1;
}

void SP_misc_ctf_banner(edict_t *ent)
{
    ent->movetype = MOVETYPE_NONE;
    ent->solid = SOLID_NOT;
    ent->s.modelindex = gi.modelindex("models/ctf/banner/tris.md2");
    if (ent->spawnflags & 1) // team2
        ent->s.skinnum = 1;

    ent->s.frame = Q_rand_uniform(16);
    gi.linkentity(ent);

    ent->think = misc_ctf_banner_think;
    ent->nextthink = level.framenum + 1;
}

/*QUAKED misc_ctf_small_banner (1 .5 0) (-4 -32 0) (4 32 124) TEAM2
The origin is the bottom of the banner.
The banner is 124 tall.
*/
void SP_misc_ctf_small_banner(edict_t *ent)
{
    ent->movetype = MOVETYPE_NONE;
    ent->solid = SOLID_NOT;
    ent->s.modelindex = gi.modelindex("models/ctf/banner/small.md2");
    if (ent->spawnflags & 1) // team2
        ent->s.skinnum = 1;

    ent->s.frame = Q_rand_uniform(16);
    gi.linkentity(ent);

    ent->think = misc_ctf_banner_think;
    ent->nextthink = level.framenum + 1;
}

/*-----------------------------------------------------------------------*/

static void SetLevelName(ctf_pmenu_t *p)
{
    static char levelname[33];

    levelname[0] = '*';
    if (g_edicts[0].message)
        Q_strlcpy(levelname + 1, g_edicts[0].message, sizeof(levelname) - 1);
    else
        Q_strlcpy(levelname + 1, level.mapname, sizeof(levelname) - 1);
    p->text = levelname;
}

/*-----------------------------------------------------------------------*/

/* ELECTIONS */

bool CTFBeginElection(edict_t *ent, elect_t type, char *msg)
{
    int i;
    int count;
    edict_t *e;

    if (electpercentage->value == 0) {
        gi.cprintf(ent, PRINT_HIGH, "Elections are disabled, only an admin can process this action.\n");
        return false;
    }

    if (ctfgame.election != ELECT_NONE) {
        gi.cprintf(ent, PRINT_HIGH, "Election already in progress.\n");
        return false;
    }

    // clear votes.  The electorate is the PEOPLE: a bot never votes, so
    // counting one only raises the bar -- one person and five bots needed four
    // votes from nobody, and no admin vote, warp or match request could pass on
    // a server the fill had seated.
    count = 0;
    for (i = 1; i <= game.maxclients; i++) {
        e = g_edicts + i;
        e->client->resp.voted = false;
        if (e->inuse && !(e->flags & FL_BOTCLIENT))
            count++;
    }

    if (count < 2) {
        gi.cprintf(ent, PRINT_HIGH, "Not enough players for election.\n");
        return false;
    }

    ctfgame.etarget = ent;
    ctfgame.eframe = ent->client->resp.enterframe;
    ctfgame.election = type;
    ctfgame.evotes = 0;
    // At least one: the test below is `evotes >= needvotes` after a vote, so a
    // percentage that rounds to zero passes on the first yes rather than never.
    ctfgame.needvotes = (count * electpercentage->value) / 100;
    if (ctfgame.needvotes < 1)
        ctfgame.needvotes = 1;
    ctfgame.electtime = level.time + 20; // twenty seconds for election
    Q_strlcpy(ctfgame.emsg, msg, sizeof(ctfgame.emsg));

    // tell everyone
    gi.bprintf(PRINT_CHAT, "%s\n", ctfgame.emsg);
    gi.bprintf(PRINT_HIGH, "Type YES or NO to vote on this request.\n");
    gi.bprintf(PRINT_HIGH, "Votes: %d  Needed: %d  Time left: %ds\n", ctfgame.evotes, ctfgame.needvotes,
               (int)(ctfgame.electtime - level.time));

    return true;
}

void DoRespawn(edict_t *ent);

void CTFResetAllPlayers(void)
{
    int i;
    edict_t *ent;

    for (i = 1; i <= game.maxclients; i++) {
        ent = g_edicts + i;
        if (!ent->inuse)
            continue;

        if (ent->client->ctf_menu)
            ctf_PMenu_Close(ent);

        CTFPlayerResetGrapple(ent);
        CTFDeadDropFlag(ent);
        CTFDeadDropTech(ent);

        ent->client->resp.ctf_team = CTF_NOTEAM;
        ent->client->resp.ready = false;

        ent->svflags &= SVF_BOT;    // keeping a bot's flag, as CTFTeam_f does
        ent->flags &= ~FL_GODMODE;
        PutClientInServer(ent);
    }

    // reset the level
    CTFResetTech();
    CTFResetFlags();

    for (ent = g_edicts + 1, i = 1; i < globals.num_edicts; i++, ent++) {
        if (ent->inuse && !ent->client) {
            if (ent->solid == SOLID_NOT && ent->think == DoRespawn &&
                ent->nextthink >= level.framenum) {
                ent->nextthink = 0;
                DoRespawn(ent);
            }
        }
    }
    if (ctfgame.match == MATCH_SETUP)
        ctfgame.matchtime = level.time + matchsetuptime->value * 60;
}

void CTFAssignGhost(edict_t *ent)
{
    int ghost, i;

    for (ghost = 0; ghost < MAX_CLIENTS; ghost++)
        if (!ctfgame.ghosts[ghost].code)
            break;
    if (ghost == MAX_CLIENTS)
        return;
    ctfgame.ghosts[ghost].team = ent->client->resp.ctf_team;
    ctfgame.ghosts[ghost].score = 0;
    for (;;) {
        ctfgame.ghosts[ghost].code = 10000 + (Q_rand_uniform(90000));
        for (i = 0; i < MAX_CLIENTS; i++)
            if (i != ghost && ctfgame.ghosts[i].code == ctfgame.ghosts[ghost].code)
                break;
        if (i == MAX_CLIENTS)
            break;
    }
    ctfgame.ghosts[ghost].ent = ent;
    Q_strlcpy(ctfgame.ghosts[ghost].netname, ent->client->pers.netname,
              sizeof(ctfgame.ghosts[ghost].netname));
    ent->client->resp.ghost = ctfgame.ghosts + ghost;
    gi.cprintf(ent, PRINT_CHAT, "Your ghost code is **** %d ****\n", ctfgame.ghosts[ghost].code);
    gi.cprintf(ent, PRINT_HIGH, "If you lose connection, you can rejoin with your score "
               "intact by typing \"ghost %d\".\n", ctfgame.ghosts[ghost].code);
}

// start a match
void CTFStartMatch(void)
{
    int i;
    edict_t *ent;

    ctfgame.match = MATCH_GAME;
    ctfgame.matchtime = level.time + matchtime->value * 60;
    ctfgame.countdown = false;

    ctfgame.team1 = ctfgame.team2 = 0;

    memset(ctfgame.ghosts, 0, sizeof(ctfgame.ghosts));

    for (i = 1; i <= game.maxclients; i++) {
        ent = g_edicts + i;
        if (!ent->inuse)
            continue;

        ent->client->resp.score = 0;
        ent->client->resp.ctf_state = 0;
        ent->client->resp.ghost = NULL;

        gi.centerprintf(ent, "******************\n\nMATCH HAS STARTED!\n\n******************");

        if (ent->client->resp.ctf_team != CTF_NOTEAM) {
            // make up a ghost code
            CTFAssignGhost(ent);
            CTFPlayerResetGrapple(ent);
            // Keeping a bot's flag, as CTFTeam_f does.
            ent->svflags = (ent->svflags & SVF_BOT) | SVF_NOCLIENT;
            ent->flags &= ~FL_GODMODE;

            ent->client->respawn_framenum = level.framenum + (1.0f + ((Q_rand_uniform(30)) / 10.0f)) * BASE_FRAMERATE;
            ent->client->ps.pmove.pm_type = PM_DEAD;
            ent->client->anim_priority = ANIM_DEATH;
            ent->s.frame = FRAME_death308 - 1;
            ent->client->anim_end = FRAME_death308;
            ent->deadflag = DEAD_DEAD;
            ent->movetype = MOVETYPE_NOCLIP;
            ent->client->ps.gunindex = 0;
            gi.linkentity(ent);
        }
    }
}

void CTFEndMatch(void)
{
    ctfgame.match = MATCH_POST;
    gi.bprintf(PRINT_CHAT, "MATCH COMPLETED!\n");

    CTFCalcScores();

    gi.bprintf(PRINT_HIGH, "RED TEAM:  %d captures, %d points\n",
               ctfgame.team1, ctfgame.total1);
    gi.bprintf(PRINT_HIGH, "BLUE TEAM:  %d captures, %d points\n",
               ctfgame.team2, ctfgame.total2);

    if (ctfgame.team1 > ctfgame.team2)
        gi.bprintf(PRINT_CHAT, "RED team won over the BLUE team by %d CAPTURES!\n",
                   ctfgame.team1 - ctfgame.team2);
    else if (ctfgame.team2 > ctfgame.team1)
        gi.bprintf(PRINT_CHAT, "BLUE team won over the RED team by %d CAPTURES!\n",
                   ctfgame.team2 - ctfgame.team1);
    else if (ctfgame.total1 > ctfgame.total2) // frag tie breaker
        gi.bprintf(PRINT_CHAT, "RED team won over the BLUE team by %d POINTS!\n",
                   ctfgame.total1 - ctfgame.total2);
    else if (ctfgame.total2 > ctfgame.total1)
        gi.bprintf(PRINT_CHAT, "BLUE team won over the RED team by %d POINTS!\n",
                   ctfgame.total2 - ctfgame.total1);
    else
        gi.bprintf(PRINT_CHAT, "TIE GAME!\n");

    G_EndLevel();
}

bool CTFNextMap(void)
{
    if (ctfgame.match == MATCH_POST) {
        ctfgame.match = MATCH_SETUP;
        CTFResetAllPlayers();
        return true;
    }
    return false;
}

void CTFWinElection(void)
{
    switch (ctfgame.election) {
    case ELECT_MATCH :
        // reset into match mode
        if (competition->value < 3)
            gi.cvar_set("competition", "2");
        ctfgame.match = MATCH_SETUP;
        CTFResetAllPlayers();
        break;

    case ELECT_ADMIN :
        // To the client who asked, and that is not "whoever holds the slot
        // now": one that leaves inside the twenty seconds hands its edict to
        // the next connection, which Threewave then made an admin.  A new
        // connection's InitClientResp stamps a later `enterframe`, and nothing
        // under ctf moves it in between.
        if (!ctfgame.etarget->inuse ||
            ctfgame.etarget->client->resp.enterframe != ctfgame.eframe) {
            gi.bprintf(PRINT_HIGH, "The admin request was cancelled: the player who made it has left.\n");
            break;
        }
        ctfgame.etarget->client->resp.admin = true;
        gi.bprintf(PRINT_HIGH, "%s has become an admin.\n", ctfgame.etarget->client->pers.netname);
        gi.cprintf(ctfgame.etarget, PRINT_HIGH, "Type 'admin' to access the adminstration menu.\n");
        break;

    case ELECT_MAP :
        gi.bprintf(PRINT_HIGH, "%s is warping to level %s.\n",
                   ctfgame.etarget->client->pers.netname, ctfgame.elevel);
        Q_strlcpy(level.forcemap, ctfgame.elevel, sizeof(level.forcemap));
        G_EndLevel();
        break;
        default:
            break;
    }
    ctfgame.election = ELECT_NONE;
}

void CTFVoteYes(edict_t *ent)
{
    if (ctfgame.election == ELECT_NONE) {
        gi.cprintf(ent, PRINT_HIGH, "No election is in progress.\n");
        return;
    }
    if (ent->client->resp.voted) {
        gi.cprintf(ent, PRINT_HIGH, "You already voted.\n");
        return;
    }
    if (ctfgame.etarget == ent) {
        gi.cprintf(ent, PRINT_HIGH, "You can't vote for yourself.\n");
        return;
    }

    ent->client->resp.voted = true;

    ctfgame.evotes++;
    if (ctfgame.evotes >= ctfgame.needvotes) {
        // the election has been won
        CTFWinElection();
        return;
    }
    gi.bprintf(PRINT_HIGH, "%s\n", ctfgame.emsg);
    gi.bprintf(PRINT_CHAT, "Votes: %d  Needed: %d  Time left: %ds\n", ctfgame.evotes, ctfgame.needvotes,
               (int)(ctfgame.electtime - level.time));
}

void CTFVoteNo(edict_t *ent)
{
    if (ctfgame.election == ELECT_NONE) {
        gi.cprintf(ent, PRINT_HIGH, "No election is in progress.\n");
        return;
    }
    if (ent->client->resp.voted) {
        gi.cprintf(ent, PRINT_HIGH, "You already voted.\n");
        return;
    }
    if (ctfgame.etarget == ent) {
        gi.cprintf(ent, PRINT_HIGH, "You can't vote for yourself.\n");
        return;
    }

    ent->client->resp.voted = true;

    gi.bprintf(PRINT_HIGH, "%s\n", ctfgame.emsg);
    gi.bprintf(PRINT_CHAT, "Votes: %d  Needed: %d  Time left: %ds\n", ctfgame.evotes, ctfgame.needvotes,
               (int)(ctfgame.electtime - level.time));
}

void CTFReady(edict_t *ent)
{
    int i, j;
    edict_t *e;
    int t1, t2;

    if (ent->client->resp.ctf_team == CTF_NOTEAM) {
        gi.cprintf(ent, PRINT_HIGH, "Pick a team first (hit <TAB> for menu)\n");
        return;
    }

    if (ctfgame.match != MATCH_SETUP) {
        gi.cprintf(ent, PRINT_HIGH, "A match is not being setup.\n");
        return;
    }

    if (ent->client->resp.ready) {
        gi.cprintf(ent, PRINT_HIGH, "You have already commited.\n");
        return;
    }

    ent->client->resp.ready = true;
    gi.bprintf(PRINT_HIGH, "%s is ready.\n", ent->client->pers.netname);

    t1 = t2 = 0;
    for (j = 0, i = 1; i <= game.maxclients; i++) {
        e = g_edicts + i;
        if (!e->inuse)
            continue;
        if (e->client->resp.ctf_team != CTF_NOTEAM && !e->client->resp.ready)
            j++;
        if (e->client->resp.ctf_team == CTF_TEAM1)
            t1++;
        else if (e->client->resp.ctf_team == CTF_TEAM2)
            t2++;
    }
    if (!j && t1 && t2) {
        // everyone has commited
        gi.bprintf(PRINT_CHAT, "All players have commited.  Match starting\n");
        ctfgame.match = MATCH_PREGAME;
        ctfgame.matchtime = level.time + matchstarttime->value;
        ctfgame.countdown = false;
        gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("misc/talk1.wav"), 1, ATTN_NONE, 0);
    }
}

void CTFNotReady(edict_t *ent)
{
    if (ent->client->resp.ctf_team == CTF_NOTEAM) {
        gi.cprintf(ent, PRINT_HIGH, "Pick a team first (hit <TAB> for menu)\n");
        return;
    }

    if (ctfgame.match != MATCH_SETUP && ctfgame.match != MATCH_PREGAME) {
        gi.cprintf(ent, PRINT_HIGH, "A match is not being setup.\n");
        return;
    }

    if (!ent->client->resp.ready) {
        gi.cprintf(ent, PRINT_HIGH, "You haven't commited.\n");
        return;
    }

    ent->client->resp.ready = false;
    gi.bprintf(PRINT_HIGH, "%s is no longer ready.\n", ent->client->pers.netname);

    if (ctfgame.match == MATCH_PREGAME) {
        gi.bprintf(PRINT_CHAT, "Match halted.\n");
        ctfgame.match = MATCH_SETUP;
        ctfgame.matchtime = level.time + matchsetuptime->value * 60;
    }
}

void CTFGhost(edict_t *ent)
{
    int i;
    int n;

    if (gi.argc() < 2) {
        gi.cprintf(ent, PRINT_HIGH, "Usage:  ghost <code>\n");
        return;
    }

    if (ent->client->resp.ctf_team != CTF_NOTEAM) {
        gi.cprintf(ent, PRINT_HIGH, "You are already in the game.\n");
        return;
    }
    if (ctfgame.match != MATCH_GAME) {
        gi.cprintf(ent, PRINT_HIGH, "No match is in progress.\n");
        return;
    }

    n = atoi(gi.argv(1));

    for (i = 0; i < MAX_CLIENTS; i++) {
        if (ctfgame.ghosts[i].code && ctfgame.ghosts[i].code == n) {
            gi.cprintf(ent, PRINT_HIGH, "Ghost code accepted, your position has been reinstated.\n");
            ctfgame.ghosts[i].ent->client->resp.ghost = NULL;
            ent->client->resp.ctf_team = ctfgame.ghosts[i].team;
            ent->client->resp.ghost = ctfgame.ghosts + i;
            ent->client->resp.score = ctfgame.ghosts[i].score;
            ent->client->resp.ctf_state = 0;
            ctfgame.ghosts[i].ent = ent;
            ent->svflags &= SVF_BOT;    // keeping a bot's flag, as CTFTeam_f does
            ent->flags &= ~FL_GODMODE;
            PutClientInServer(ent);
            gi.bprintf(PRINT_HIGH, "%s has been reinstated to %s team.\n",
                       ent->client->pers.netname, CTFTeamName(ent->client->resp.ctf_team));
            return;
        }
    }
    gi.cprintf(ent, PRINT_HIGH, "Invalid ghost code.\n");
}

bool CTFMatchSetup(void)
{
    if (ctfgame.match == MATCH_SETUP || ctfgame.match == MATCH_PREGAME)
        return true;
    return false;
}

bool CTFMatchOn(void)
{
    if (ctfgame.match == MATCH_GAME)
        return true;
    return false;
}

/*-----------------------------------------------------------------------*/

void CTFJoinTeam1(edict_t *ent, ctf_pmenuhnd_t *p);
void CTFJoinTeam2(edict_t *ent, ctf_pmenuhnd_t *p);
void CTFCredits(edict_t *ent, ctf_pmenuhnd_t *p);
void CTFReturnToMain(edict_t *ent, ctf_pmenuhnd_t *p);
void CTFChaseCam(edict_t *ent, ctf_pmenuhnd_t *p);

ctf_pmenu_t creditsmenu[] = {
    { "*Quake II",                      CTF_PMENU_ALIGN_CENTER, NULL },
    { "*ThreeWave Capture the Flag",    CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                             CTF_PMENU_ALIGN_CENTER, NULL },
    { "*Programming",                   CTF_PMENU_ALIGN_CENTER, NULL },
    { "Dave 'Zoid' Kirsch",             CTF_PMENU_ALIGN_CENTER, NULL },
    { "*Level Design",                  CTF_PMENU_ALIGN_CENTER, NULL },
    { "Christian Antkow",               CTF_PMENU_ALIGN_CENTER, NULL },
    { "Tim Willits",                    CTF_PMENU_ALIGN_CENTER, NULL },
    { "Dave 'Zoid' Kirsch",             CTF_PMENU_ALIGN_CENTER, NULL },
    { "*Art",                           CTF_PMENU_ALIGN_CENTER, NULL },
    { "Adrian Carmack Paul Steed",      CTF_PMENU_ALIGN_CENTER, NULL },
    { "Kevin Cloud",                    CTF_PMENU_ALIGN_CENTER, NULL },
    { "*Sound",                         CTF_PMENU_ALIGN_CENTER, NULL },
    { "Tom 'Bjorn' Klok",               CTF_PMENU_ALIGN_CENTER, NULL },
    { "*Original CTF Art Design",       CTF_PMENU_ALIGN_CENTER, NULL },
    { "Brian 'Whaleboy' Cozzens",       CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                             CTF_PMENU_ALIGN_CENTER, NULL },
    { "Return to Main Menu",            CTF_PMENU_ALIGN_LEFT, CTFReturnToMain }
};

static const int jmenu_level = 2;
static const int jmenu_match = 3;
static const int jmenu_red = 5;
static const int jmenu_blue = 7;
static const int jmenu_chase = 9;
static const int jmenu_myrole = 4;     // IG: IG-62 My Role, in Threewave's empty row above Join Red
static const int jmenu_reqmatch = 12;   // IG: IG-52 one row down, Fastest Captures sits under Chase Camera

ctf_pmenu_t joinmenu[] = {
    { "*Quake II",          CTF_PMENU_ALIGN_CENTER, NULL },
    { "*ThreeWave Capture the Flag",    CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { "Join Red Team",      CTF_PMENU_ALIGN_LEFT, CTFJoinTeam1 },
    { NULL,                 CTF_PMENU_ALIGN_LEFT, NULL },
    { "Join Blue Team",     CTF_PMENU_ALIGN_LEFT, CTFJoinTeam2 },
    { NULL,                 CTF_PMENU_ALIGN_LEFT, NULL },
    { "Chase Camera",       CTF_PMENU_ALIGN_LEFT, CTFChaseCam },
    { "Fastest Captures",   CTF_PMENU_ALIGN_LEFT, IG_CapTimesMenu },   // IG: IG-52 (with ig_captimes)
    { "Credits",            CTF_PMENU_ALIGN_LEFT, CTFCredits },
    { NULL,                 CTF_PMENU_ALIGN_LEFT, NULL },
    { "Use [ and ] to move cursor", CTF_PMENU_ALIGN_LEFT, NULL },
    { "ENTER to select",    CTF_PMENU_ALIGN_LEFT, NULL },
    { "ESC to Exit Menu",   CTF_PMENU_ALIGN_LEFT, NULL },
    { "(TAB to Return)",    CTF_PMENU_ALIGN_LEFT, NULL },
    { "v" CTF_STRING_VERSION,   CTF_PMENU_ALIGN_RIGHT, NULL },
};

ctf_pmenu_t nochasemenu[] = {
    { "*Quake II",          CTF_PMENU_ALIGN_CENTER, NULL },
    { "*ThreeWave Capture the Flag",    CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { "No one to chase",    CTF_PMENU_ALIGN_LEFT, NULL },
    { NULL,                 CTF_PMENU_ALIGN_CENTER, NULL },
    { "Return to Main Menu", CTF_PMENU_ALIGN_LEFT, CTFReturnToMain }
};

void CTFJoinTeam(edict_t *ent, int desired_team)
{
    char *s;

    ctf_PMenu_Close(ent);

    ent->svflags &= ~SVF_NOCLIENT;
    ent->client->resp.ctf_team = desired_team;
    ent->client->resp.ctf_state = 0;
    s = Info_ValueForKey(ent->client->pers.userinfo, "skin");
    CTFAssignSkin(ent, s);

    // assign a ghost if we are in match mode
    if (ctfgame.match == MATCH_GAME) {
        if (ent->client->resp.ghost)
            ent->client->resp.ghost->code = 0;
        ent->client->resp.ghost = NULL;
        CTFAssignGhost(ent);
    }

    PutClientInServer(ent);
    // add a teleportation effect
    ent->s.event = EV_PLAYER_TELEPORT;
    // hold in place briefly
    ent->client->ps.pmove.pm_flags = PMF_TIME_TELEPORT;
    ent->client->ps.pmove.pm_time = 112 >> PM_TIME_SHIFT;
    gi.bprintf(PRINT_HIGH, "%s joined the %s team.\n",
               ent->client->pers.netname, CTFTeamName(desired_team));

    if (ctfgame.match == MATCH_SETUP) {
        gi.centerprintf(ent,    "***********************\n"
                        "Type \"ready\" in console\n"
                        "to ready up.\n"
                        "***********************");
    }
}

void CTFJoinTeam1(edict_t *ent, ctf_pmenuhnd_t *p)
{
    CTFJoinTeam(ent, CTF_TEAM1);
}

void CTFJoinTeam2(edict_t *ent, ctf_pmenuhnd_t *p)
{
    CTFJoinTeam(ent, CTF_TEAM2);
}

void CTFChaseCam(edict_t *ent, ctf_pmenuhnd_t *p)
{
    int i;
    edict_t *e;

    if (ent->client->chase_target && IG_ChaseMenuNext(ent)) {   // IG: IG-80 the next camera mode, the menu kept open
        ctf_PMenu_Close(ent);   // IG
        CTFOpenJoinMenu(ent);   // IG
        return;   // IG
    }   // IG
    if (ent->client->chase_target) {
        ent->client->chase_target = NULL;
        ent->client->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
        ctf_PMenu_Close(ent);
        return;
    }

    for (i = 1; i <= game.maxclients; i++) {
        e = g_edicts + i;
        if (e->inuse && e->solid != SOLID_NOT) {
            ent->client->chase_target = e;
            ctf_PMenu_Close(ent);
            ent->client->update_chase = true;
            return;
        }
    }

    SetLevelName(nochasemenu + jmenu_level);

    ctf_PMenu_Close(ent);
    ctf_PMenu_Open(ent, nochasemenu, -1, sizeof(nochasemenu) / sizeof(ctf_pmenu_t), NULL);
}

void CTFReturnToMain(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);
    CTFOpenJoinMenu(ent);
}

void CTFRequestMatch(edict_t *ent, ctf_pmenuhnd_t *p)
{
    char text[1024];

    ctf_PMenu_Close(ent);

    Q_snprintf(text, sizeof(text), "%s has requested to switch to competition mode.",
               ent->client->pers.netname);
    CTFBeginElection(ent, ELECT_MATCH, text);
}

void DeathmatchScoreboard(edict_t *ent);

void CTFShowScores(edict_t *ent, ctf_pmenu_t *p)
{
    ctf_PMenu_Close(ent);

    ent->client->showscores = true;
    ent->client->showinventory = false;
    DeathmatchScoreboard(ent);
}

int CTFUpdateJoinMenu(edict_t *ent)
{
    static char team1players[32];
    static char team2players[32];
    int num1, num2, i;

    if (ctfgame.match >= MATCH_PREGAME && matchlock->value) {
        joinmenu[jmenu_red].text = "MATCH IS LOCKED";
        joinmenu[jmenu_red].SelectFunc = NULL;
        joinmenu[jmenu_blue].text = "  (entry is not permitted)";
        joinmenu[jmenu_blue].SelectFunc = NULL;
    } else {
        if (ctfgame.match >= MATCH_PREGAME) {
            joinmenu[jmenu_red].text = "Join Red MATCH Team";
            joinmenu[jmenu_blue].text = "Join Blue MATCH Team";
        } else {
            joinmenu[jmenu_red].text = "Join Red Team";
            joinmenu[jmenu_blue].text = "Join Blue Team";
        }
        joinmenu[jmenu_red].SelectFunc = CTFJoinTeam1;
        joinmenu[jmenu_blue].SelectFunc = CTFJoinTeam2;
    }

    if (ctf_forcejoin->string && *ctf_forcejoin->string) {
        if (Q_stricmp(ctf_forcejoin->string, "red") == 0) {
            joinmenu[jmenu_blue].text = NULL;
            joinmenu[jmenu_blue].SelectFunc = NULL;
        } else if (Q_stricmp(ctf_forcejoin->string, "blue") == 0) {
            joinmenu[jmenu_red].text = NULL;
            joinmenu[jmenu_red].SelectFunc = NULL;
        }
    }

    if (ent->client->chase_target)
        joinmenu[jmenu_chase].text = IG_ChaseMenuRow(ent) ? (char *)IG_ChaseMenuRow(ent) : "Leave Chase Camera";   // IG: IG-80 the mode
    else
        joinmenu[jmenu_chase].text = "Chase Camera";

    SetLevelName(joinmenu + jmenu_level);
    IG_RoleMenuRow(ent, joinmenu + jmenu_myrole);   // IG: IG-62

    num1 = num2 = 0;
    for (i = 0; i < game.maxclients; i++) {
        if (!g_edicts[i + 1].inuse)
            continue;
        if (game.clients[i].resp.ctf_team == CTF_TEAM1)
            num1++;
        else if (game.clients[i].resp.ctf_team == CTF_TEAM2)
            num2++;
    }

    Q_snprintf(team1players, sizeof(team1players), "  (%d players)", num1);
    Q_snprintf(team2players, sizeof(team2players), "  (%d players)", num2);

    switch (ctfgame.match) {
    case MATCH_NONE :
        joinmenu[jmenu_match].text = NULL;
        break;

    case MATCH_SETUP :
        joinmenu[jmenu_match].text = "*MATCH SETUP IN PROGRESS";
        break;

    case MATCH_PREGAME :
        joinmenu[jmenu_match].text = "*MATCH STARTING";
        break;

    case MATCH_GAME :
        joinmenu[jmenu_match].text = "*MATCH IN PROGRESS";
        break;
        default:
            break;
    }

    if (joinmenu[jmenu_red].text)
        joinmenu[jmenu_red + 1].text = team1players;
    else
        joinmenu[jmenu_red + 1].text = NULL;
    if (joinmenu[jmenu_blue].text)
        joinmenu[jmenu_blue + 1].text = team2players;
    else
        joinmenu[jmenu_blue + 1].text = NULL;

    joinmenu[jmenu_reqmatch].text = NULL;
    joinmenu[jmenu_reqmatch].SelectFunc = NULL;
    if (competition->value && ctfgame.match < MATCH_SETUP) {
        joinmenu[jmenu_reqmatch].text = "Request Match";
        joinmenu[jmenu_reqmatch].SelectFunc = CTFRequestMatch;
    }

    // The team a joiner is pointed at: the short one, either on a tie, which
    // is CTFForceAssignTeam's answer too.  Threewave compares the other way
    // round.  1.02 returned CTF_TEAM1 from both arms, so its cursor sat on red
    // whenever the counts differed; 1.09b mended the second arm, by which time
    // CTFOpenJoinMenu's rows were unselectable and the hint showed nowhere.
    if (num1 < num2)
        return CTF_TEAM1;
    else if (num2 < num1)
        return CTF_TEAM2;
    return (Q_rand() & 1) ? CTF_TEAM1 : CTF_TEAM2;
}

void CTFOpenJoinMenu(edict_t *ent)
{
    int team;

    // The cursor's hint, by row name.  Threewave 1.09b gave the menu a match
    // row (`jmenu_match`) and kept 1.02's literals 8, 4 and 6, which now
    // name unselectable rows, so ctf_PMenu_Open always fell back to the first
    // selectable one: "Join Red" whichever team was short, and never "Leave
    // Chase Camera" for a client that was chasing.  The hint itself is the
    // short team (CTFUpdateJoinMenu).
    team = CTFUpdateJoinMenu(ent);
    if (ent->client->chase_target)
        team = jmenu_chase;
    else if (team == CTF_TEAM1)
        team = jmenu_red;
    else
        team = jmenu_blue;
    ctf_PMenu_Open(ent, joinmenu, team, sizeof(joinmenu) / sizeof(ctf_pmenu_t), NULL);
}

void CTFCredits(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);
    ctf_PMenu_Open(ent, creditsmenu, -1, sizeof(creditsmenu) / sizeof(ctf_pmenu_t), NULL);
}

bool CTFStartClient(edict_t *ent)
{
    if (ent->client->resp.ctf_team != CTF_NOTEAM)
        return false;

    // A bot is always forced onto a team, because the alternative
    // branch below opens a join menu and a bot has nothing to press it with:
    // without this arm a `ctf` server with DF_CTF_FORCEJOIN clear spawns every
    // bot as a noclipping CTF_NOTEAM observer that never fires a shot, which is
    // what it did.  `botctfteam` is how the operator picks the team and it
    // travels as the `ctfteam` userinfo key, set in BotAddDeathmatch -- until
    // now it was written by the bot layer and read by nobody.
    //
    // The donor's arm is #ifdef BOT and sits exactly here, ahead of the
    // FORCEJOIN test.  The `ctfgame.match` half of that test is not the donor's
    // -- the module's Threewave 1.02 has no match system, so it cannot decide
    // this -- and
    // gating the bot on it would leave the bot an observer holding a menu.
    // Joining mid-match is not the thing the menu branch prevents anyway:
    // CTFJoinTeam lets a human do it and assigns a ghost.  What a bot cannot do
    // is type `ready`, so a bot that joins during MATCH_SETUP is ready by
    // construction -- otherwise one bot wedges a competition server's countdown
    // forever, and `sv addbot` was already the operator's commitment.
    if (ent->flags & FL_BOT) {
        char *s = Info_ValueForKey(ent->client->pers.userinfo, "ctfteam");
        int ctfteam = Q_atoi(s);

        if (ctfteam == CTF_TEAM1)
            ent->client->resp.ctf_team = CTF_TEAM1;
        else if (ctfteam == CTF_TEAM2)
            ent->client->resp.ctf_team = CTF_TEAM2;
        else
            CTFForceAssignTeam(ent->client);

        ent->client->resp.ctf_state = 0;
        s = Info_ValueForKey(ent->client->pers.userinfo, "skin");
        CTFAssignSkin(ent, s);

        if (ctfgame.match == MATCH_SETUP)
            ent->client->resp.ready = true;

        return false;
    }

    if (!((int)dmflags->value & DF_CTF_FORCEJOIN) || ctfgame.match >= MATCH_SETUP) {
        // start as 'observer'
        ent->movetype = MOVETYPE_NOCLIP;
        ent->solid = SOLID_NOT;
        ent->svflags |= SVF_NOCLIENT;
        ent->client->resp.ctf_team = CTF_NOTEAM;
        ent->client->ps.gunindex = 0;
        gi.linkentity(ent);

        CTFOpenJoinMenu(ent);
        return true;
    }

    // Force-join, and a client on no team: a connect has already been given
    // one (CTFAssignTeam), so this is CTFResetAllPlayers putting everybody back
    // on none -- a match vote, an admin reset, a setup that timed out.  Threewave
    // returns here and the client spawns solid and teamless, which this tree's
    // observer predicate reads as an observer that can be shot: no firing, no
    // pickups, no join menu.  They are assigned a side as a connect would be.
    CTFForceAssignTeam(ent->client);
    CTFAssignSkin(ent, Info_ValueForKey(ent->client->pers.userinfo, "skin"));
    return false;
}

void CTFObserver(edict_t *ent)
{
    char        userinfo[MAX_INFO_STRING];

    // start as 'observer'
    //
    // The port lost this guard's braces, message and return, so the test covered
    // only the grapple reset -- and covered it for the client that was *already*
    // an observer rather than the one becoming one, leaving a player who types
    // `observer` mid-swing winched around the map.  One fix was to drop the
    // guard; q2pro fixed it by restoring what the 1.52 release
    // actually had, which is this, and that gives it the decision.
    if (ent->movetype == MOVETYPE_NOCLIP) {
        gi.cprintf(ent, PRINT_HIGH, "You are already an observer.\n");
        return;
    }

    CTFPlayerResetGrapple(ent);
    CTFDeadDropFlag(ent);
    CTFDeadDropTech(ent);

    ent->deadflag = DEAD_NO;
    ent->movetype = MOVETYPE_NOCLIP;
    ent->solid = SOLID_NOT;
    ent->svflags |= SVF_NOCLIENT;
    ent->client->resp.ctf_team = CTF_NOTEAM;
    ent->client->ps.gunindex = 0;
    ent->client->resp.score = 0;
    // `observer` stays THREEWAVE's verb under ctf -- it drops the
    // flag, drops the tech and resets the score, none of which the Gladiator
    // toggle knows about -- and the Gladiator CAMERAS come with it.  Setting
    // the flag is what puts DoObserver in the frame, so a CTF spectator gets
    // autocam, chasecam and the rest for the first time; without it the six
    // camera verbs would resolve and do nothing.
    if (G_GladiatorObserver()) {
        ent->flags |= FL_OBSERVER;
        ent->client->camera.ent = ent;
        CheckValidCamera(ent);
    }
    memcpy(userinfo, ent->client->pers.userinfo, sizeof(userinfo));
    InitClientPersistant(ent->client, true);
    ClientUserinfoChanged(ent, userinfo);
    gi.linkentity(ent);
    CTFOpenJoinMenu(ent);
}

bool CTFInMatch(void)
{
    if (ctfgame.match > MATCH_NONE)
        return true;
    return false;
}

bool CTFCheckRules(void)
{
    int t;
    int i, j;
    char text[64];
    edict_t *ent;

    if (ctfgame.election != ELECT_NONE && ctfgame.electtime <= level.time) {
        gi.bprintf(PRINT_CHAT, "Election timed out and has been cancelled.\n");
        ctfgame.election = ELECT_NONE;
    }

    if (ctfgame.match != MATCH_NONE) {
        t = ctfgame.matchtime - level.time;

        // no team warnings in match mode
        ctfgame.warnactive = 0;

        if (t <= 0) { // time ended on something
            switch (ctfgame.match) {
            case MATCH_SETUP :
                // go back to normal mode
                if (competition->value < 3) {
                    ctfgame.match = MATCH_NONE;
                    gi.cvar_set("competition", "1");
                    CTFResetAllPlayers();
                } else {
                    // reset the time
                    ctfgame.matchtime = level.time + matchsetuptime->value * 60;
                }
                return false;

            case MATCH_PREGAME :
                // match started!
                CTFStartMatch();
                gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("misc/tele_up.wav"), 1, ATTN_NONE, 0);
                return false;

            case MATCH_GAME :
                // match ended!
                CTFEndMatch();
                gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("misc/bigtele.wav"), 1, ATTN_NONE, 0);
                return false;
                default:
                    break;
            }
        }

        if (t == ctfgame.lasttime)
            return false;

        ctfgame.lasttime = t;

        switch (ctfgame.match) {
        case MATCH_SETUP :
            for (j = 0, i = 1; i <= game.maxclients; i++) {
                ent = g_edicts + i;
                if (!ent->inuse)
                    continue;
                if (ent->client->resp.ctf_team != CTF_NOTEAM &&
                    !ent->client->resp.ready)
                    j++;
            }

            if (competition->value < 3)
                Q_snprintf(text, sizeof(text), "%02d:%02d SETUP: %d not ready",
                           t / 60, t % 60, j);
            else
                Q_snprintf(text, sizeof(text), "SETUP: %d not ready", j);

            gi.configstring(CONFIG_CTF_MATCH, text);
            break;

        case MATCH_PREGAME :
            Q_snprintf(text, sizeof(text), "%02d:%02d UNTIL START",
                       t / 60, t % 60);
            gi.configstring(CONFIG_CTF_MATCH, text);

            if (t <= 10 && !ctfgame.countdown) {
                ctfgame.countdown = true;
                gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("world/10_0.wav"), 1, ATTN_NONE, 0);
            }
            break;

        case MATCH_GAME:
            Q_snprintf(text, sizeof(text), "%02d:%02d MATCH",
                       t / 60, t % 60);
            gi.configstring(CONFIG_CTF_MATCH, text);
            if (t <= 10 && !ctfgame.countdown) {
                ctfgame.countdown = true;
                gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("world/10_0.wav"), 1, ATTN_NONE, 0);
            }
            break;
            default:
                break;
        }
        return false;

    } else {
        int team1 = 0, team2 = 0;

        if (level.time == ctfgame.lasttime)
            return false;
        ctfgame.lasttime = level.time;
        // this is only done in non-match (public) mode

        if (warn_unbalanced->value) {
            // count up the team totals
            for (i = 1; i <= game.maxclients; i++) {
                ent = g_edicts + i;
                if (!ent->inuse)
                    continue;
                if (ent->client->resp.ctf_team == CTF_TEAM1)
                    team1++;
                else if (ent->client->resp.ctf_team == CTF_TEAM2)
                    team2++;
            }

            if (team1 - team2 >= 2 && team2 >= 2) {
                if (ctfgame.warnactive != CTF_TEAM1) {
                    ctfgame.warnactive = CTF_TEAM1;
                    gi.configstring(CONFIG_CTF_TEAMINFO, "WARNING: Red has too many players");
                }
            } else if (team2 - team1 >= 2 && team1 >= 2) {
                if (ctfgame.warnactive != CTF_TEAM2) {
                    ctfgame.warnactive = CTF_TEAM2;
                    gi.configstring(CONFIG_CTF_TEAMINFO, "WARNING: Blue has too many players");
                }
            } else
                ctfgame.warnactive = 0;
        } else
            ctfgame.warnactive = 0;

    }

    if (capturelimit->value &&
        (ctfgame.team1 >= capturelimit->value ||
         ctfgame.team2 >= capturelimit->value)) {
        gi.bprintf(PRINT_HIGH, "Capturelimit hit.\n");
        return true;
    }
    return false;
}

/*--------------------------------------------------------------------------
 * just here to help old map conversions
 *--------------------------------------------------------------------------*/

void old_teleporter_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    edict_t     *dest;
    int         i;
    vec3_t      forward;

    if (!other->client)
        return;
    dest = G_Find(NULL, FOFS(targetname), self->target);
    if (!dest) {
        gi.dprintf("Couldn't find destination\n");
        return;
    }

//ZOID
    CTFPlayerResetGrapple(other);
//ZOID

    // unlink to make sure it can't possibly interfere with KillBox
    gi.unlinkentity(other);

    VectorCopy(dest->s.origin, other->s.origin);
    VectorCopy(dest->s.origin, other->s.old_origin);
//  other->s.origin[2] += 10;

    // clear the velocity and hold them in place briefly
    VectorClear(other->velocity);
    other->client->ps.pmove.pm_time = 160 >> PM_TIME_SHIFT;   // hold time
    other->client->ps.pmove.pm_flags |= PMF_TIME_TELEPORT;

    // draw the teleport splash at source and on the player
    self->enemy->s.event = EV_PLAYER_TELEPORT;
    other->s.event = EV_PLAYER_TELEPORT;

    // set angles
    for (i = 0; i < 3; i++)
        other->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(dest->s.angles[i] - other->client->resp.cmd_angles[i]);

    other->s.angles[PITCH] = 0;
    other->s.angles[YAW] = dest->s.angles[YAW];
    other->s.angles[ROLL] = 0;
    VectorCopy(dest->s.angles, other->client->ps.viewangles);
    VectorCopy(dest->s.angles, other->client->v_angle);

    // give a little forward velocity
    AngleVectors(other->client->v_angle, forward, NULL, NULL);
    VectorScale(forward, 200, other->velocity);

    // linked before KillBox, as in the 2023 game (R-BASE-11)
    gi.linkentity(other);

    // kill anything at the destination
    if (!KillBox(other)) {
    }
}

/*QUAKED trigger_teleport (0.5 0.5 0.5) ?
Players touching this will be teleported
*/
void ctf_SP_trigger_teleport(edict_t *ent)
{
    edict_t *s;
    int i;

    if (!ent->target) {
        gi.dprintf("teleporter without a target.\n");
        G_FreeEdict(ent);
        return;
    }

    ent->svflags |= SVF_NOCLIENT;
    ent->solid = SOLID_TRIGGER;
    ent->touch = old_teleporter_touch;
    gi.setmodel(ent, ent->model);
    gi.linkentity(ent);

    // noise maker and splash effect dude
    s = G_Spawn();
    ent->enemy = s;
    for (i = 0; i < 3; i++)
        s->s.origin[i] = ent->mins[i] + (ent->maxs[i] - ent->mins[i]) / 2;
    s->s.sound = gi.soundindex("world/hum1.wav");
    gi.linkentity(s);

}

/*QUAKED info_teleport_destination (0.5 0.5 0.5) (-16 -16 -24) (16 16 32)
Point trigger_teleports at these.
*/
void ctf_SP_info_teleport_destination(edict_t *ent)
{
    ent->s.origin[2] += 16;
}

/*----------------------------------------------------------------------------------*/
/* ADMIN */

typedef struct admin_settings_s {
    int matchlen;
    int matchsetuplen;
    int matchstartlen;
    bool weaponsstay;
    bool instantitems;
    bool quaddrop;
    bool instantweap;
    bool matchlock;
} admin_settings_t;

#define SETMENU_SIZE (7 + 5)

void CTFAdmin_UpdateSettings(edict_t *ent, ctf_pmenuhnd_t *setmenu);
void CTFOpenAdminMenu(edict_t *ent);

void CTFAdmin_SettingsApply(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;
    char st[80];
    int i;

    if (settings->matchlen != matchtime->value) {
        gi.bprintf(PRINT_HIGH, "%s changed the match length to %d minutes.\n",
                   ent->client->pers.netname, settings->matchlen);
        if (ctfgame.match == MATCH_GAME) {
            // in the middle of a match, change it on the fly
            ctfgame.matchtime = (ctfgame.matchtime - matchtime->value * 60) + settings->matchlen * 60;
        }
        Q_snprintf(st, sizeof(st), "%d", settings->matchlen);
        gi.cvar_set("matchtime", st);
    }

    if (settings->matchsetuplen != matchsetuptime->value) {
        gi.bprintf(PRINT_HIGH, "%s changed the match setup time to %d minutes.\n",
                   ent->client->pers.netname, settings->matchsetuplen);
        if (ctfgame.match == MATCH_SETUP) {
            // in the middle of a match, change it on the fly
            ctfgame.matchtime = (ctfgame.matchtime - matchsetuptime->value * 60) + settings->matchsetuplen * 60;
        }
        Q_snprintf(st, sizeof(st), "%d", settings->matchsetuplen);
        gi.cvar_set("matchsetuptime", st);
    }

    if (settings->matchstartlen != matchstarttime->value) {
        gi.bprintf(PRINT_HIGH, "%s changed the match start time to %d seconds.\n",
                   ent->client->pers.netname, settings->matchstartlen);
        if (ctfgame.match == MATCH_PREGAME) {
            // in the middle of a match, change it on the fly
            ctfgame.matchtime = (ctfgame.matchtime - matchstarttime->value) + settings->matchstartlen;
        }
        Q_snprintf(st, sizeof(st), "%d", settings->matchstartlen);
        gi.cvar_set("matchstarttime", st);
    }

    if (settings->weaponsstay != !!((int)dmflags->value & DF_WEAPONS_STAY)) {
        gi.bprintf(PRINT_HIGH, "%s turned %s weapons stay.\n",
                   ent->client->pers.netname, settings->weaponsstay ? "on" : "off");
        i = (int)dmflags->value;
        if (settings->weaponsstay)
            i |= DF_WEAPONS_STAY;
        else
            i &= ~DF_WEAPONS_STAY;
        Q_snprintf(st, sizeof(st), "%d", i);
        gi.cvar_set("dmflags", st);
    }

    if (settings->instantitems != !!((int)dmflags->value & DF_INSTANT_ITEMS)) {
        gi.bprintf(PRINT_HIGH, "%s turned %s instant items.\n",
                   ent->client->pers.netname, settings->instantitems ? "on" : "off");
        i = (int)dmflags->value;
        if (settings->instantitems)
            i |= DF_INSTANT_ITEMS;
        else
            i &= ~DF_INSTANT_ITEMS;
        Q_snprintf(st, sizeof(st), "%d", i);
        gi.cvar_set("dmflags", st);
    }

    if (settings->quaddrop != !!((int)dmflags->value & DF_QUAD_DROP)) {
        gi.bprintf(PRINT_HIGH, "%s turned %s quad drop.\n",
                   ent->client->pers.netname, settings->quaddrop ? "on" : "off");
        i = (int)dmflags->value;
        if (settings->quaddrop)
            i |= DF_QUAD_DROP;
        else
            i &= ~DF_QUAD_DROP;
        Q_snprintf(st, sizeof(st), "%d", i);
        gi.cvar_set("dmflags", st);
    }

    if (settings->instantweap != !!((int)instantweap->value)) {
        gi.bprintf(PRINT_HIGH, "%s turned %s instant weapons.\n",
                   ent->client->pers.netname, settings->instantweap ? "on" : "off");
        Q_snprintf(st, sizeof(st), "%d", (int)settings->instantweap);
        gi.cvar_set("instantweap", st);
    }

    if (settings->matchlock != !!((int)matchlock->value)) {
        gi.bprintf(PRINT_HIGH, "%s turned %s match lock.\n",
                   ent->client->pers.netname, settings->matchlock ? "on" : "off");
        Q_snprintf(st, sizeof(st), "%d", (int)settings->matchlock);
        gi.cvar_set("matchlock", st);
    }

    ctf_PMenu_Close(ent);
    CTFOpenAdminMenu(ent);
}

void CTFAdmin_SettingsCancel(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);
    CTFOpenAdminMenu(ent);
}

void CTFAdmin_ChangeMatchLen(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->matchlen = (settings->matchlen % 60) + 5;
    if (settings->matchlen < 5)
        settings->matchlen = 5;

    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeMatchSetupLen(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->matchsetuplen = (settings->matchsetuplen % 60) + 5;
    if (settings->matchsetuplen < 5)
        settings->matchsetuplen = 5;

    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeMatchStartLen(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->matchstartlen = (settings->matchstartlen % 600) + 10;
    if (settings->matchstartlen < 20)
        settings->matchstartlen = 20;

    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeWeapStay(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->weaponsstay = !settings->weaponsstay;
    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeInstantItems(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->instantitems = !settings->instantitems;
    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeQuadDrop(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->quaddrop = !settings->quaddrop;
    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeInstantWeap(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->instantweap = !settings->instantweap;
    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_ChangeMatchLock(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings = p->arg;

    settings->matchlock = !settings->matchlock;
    CTFAdmin_UpdateSettings(ent, p);
}

void CTFAdmin_UpdateSettings(edict_t *ent, ctf_pmenuhnd_t *setmenu)
{
    int i = 2;
    char text[64];
    admin_settings_t *settings = setmenu->arg;

    Q_snprintf(text, sizeof(text), "Match Len:       %2d mins", settings->matchlen);
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeMatchLen);
    i++;

    Q_snprintf(text, sizeof(text), "Match Setup Len: %2d mins", settings->matchsetuplen);
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeMatchSetupLen);
    i++;

    Q_snprintf(text, sizeof(text), "Match Start Len: %2d secs", settings->matchstartlen);
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeMatchStartLen);
    i++;

    Q_snprintf(text, sizeof(text), "Weapons Stay:    %s", settings->weaponsstay ? "Yes" : "No");
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeWeapStay);
    i++;

    Q_snprintf(text, sizeof(text), "Instant Items:   %s", settings->instantitems ? "Yes" : "No");
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeInstantItems);
    i++;

    Q_snprintf(text, sizeof(text), "Quad Drop:       %s", settings->quaddrop ? "Yes" : "No");
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeQuadDrop);
    i++;

    Q_snprintf(text, sizeof(text), "Instant Weapons: %s", settings->instantweap ? "Yes" : "No");
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeInstantWeap);
    i++;

    Q_snprintf(text, sizeof(text), "Match Lock:      %s", settings->matchlock ? "Yes" : "No");
    ctf_PMenu_UpdateEntry(setmenu->entries + i, text, CTF_PMENU_ALIGN_LEFT, CTFAdmin_ChangeMatchLock);
    i++;

    ctf_PMenu_Update(ent);
}

ctf_pmenu_t def_setmenu[] = {
    { "*Settings Menu", CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,             CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //int matchlen;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //int matchsetuplen;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //int matchstartlen;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //bool weaponsstay;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //bool instantitems;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //bool quaddrop;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //bool instantweap;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },   //bool matchlock;
    { NULL,             CTF_PMENU_ALIGN_LEFT, NULL },
    { "Apply",          CTF_PMENU_ALIGN_LEFT, CTFAdmin_SettingsApply },
    { "Cancel",         CTF_PMENU_ALIGN_LEFT, CTFAdmin_SettingsCancel }
};

void CTFAdmin_Settings(edict_t *ent, ctf_pmenuhnd_t *p)
{
    admin_settings_t *settings;
    ctf_pmenuhnd_t *menu;

    ctf_PMenu_Close(ent);

    settings = gi.TagMalloc(sizeof(*settings), TAG_LEVEL);

    settings->matchlen = matchtime->value;
    settings->matchsetuplen = matchsetuptime->value;
    settings->matchstartlen = matchstarttime->value;
    settings->weaponsstay = !!((int)dmflags->value & DF_WEAPONS_STAY);
    settings->instantitems = !!((int)dmflags->value & DF_INSTANT_ITEMS);
    settings->quaddrop = !!((int)dmflags->value & DF_QUAD_DROP);
    settings->instantweap = instantweap->value != 0;
    settings->matchlock = matchlock->value != 0;

    menu = ctf_PMenu_Open(ent, def_setmenu, -1, sizeof(def_setmenu) / sizeof(ctf_pmenu_t), settings);
    CTFAdmin_UpdateSettings(ent, menu);
}

void CTFAdmin_MatchSet(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);

    if (ctfgame.match == MATCH_SETUP) {
        gi.bprintf(PRINT_CHAT, "Match has been forced to start.\n");
        ctfgame.match = MATCH_PREGAME;
        ctfgame.matchtime = level.time + matchstarttime->value;
        gi.positioned_sound(world->s.origin, world, CHAN_AUTO | CHAN_RELIABLE, gi.soundindex("misc/talk1.wav"), 1, ATTN_NONE, 0);
        ctfgame.countdown = false;
    } else if (ctfgame.match == MATCH_GAME) {
        gi.bprintf(PRINT_CHAT, "Match has been forced to terminate.\n");
        ctfgame.match = MATCH_SETUP;
        ctfgame.matchtime = level.time + matchsetuptime->value * 60;
        CTFResetAllPlayers();
    }
}

void CTFAdmin_MatchMode(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);

    if (ctfgame.match != MATCH_SETUP) {
        if (competition->value < 3)
            gi.cvar_set("competition", "2");
        ctfgame.match = MATCH_SETUP;
        CTFResetAllPlayers();
    }
}

void CTFAdmin_Reset(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);

    // go back to normal mode
    gi.bprintf(PRINT_CHAT, "Match mode has been terminated, reseting to normal game.\n");
    ctfgame.match = MATCH_NONE;
    gi.cvar_set("competition", "1");
    CTFResetAllPlayers();
}

void CTFAdmin_Cancel(edict_t *ent, ctf_pmenuhnd_t *p)
{
    ctf_PMenu_Close(ent);
}

ctf_pmenu_t adminmenu[] = {
    { "*Administration Menu",   CTF_PMENU_ALIGN_CENTER, NULL },
    { NULL,                     CTF_PMENU_ALIGN_CENTER, NULL }, // blank
    { "Settings",               CTF_PMENU_ALIGN_LEFT, CTFAdmin_Settings },
    { NULL,                     CTF_PMENU_ALIGN_LEFT, NULL },
    { NULL,                     CTF_PMENU_ALIGN_LEFT, NULL },
    { "Cancel",                 CTF_PMENU_ALIGN_LEFT, CTFAdmin_Cancel },
    { NULL,                     CTF_PMENU_ALIGN_CENTER, NULL },
};

void CTFOpenAdminMenu(edict_t *ent)
{
    adminmenu[3].text = NULL;
    adminmenu[3].SelectFunc = NULL;
    adminmenu[4].text = NULL;
    adminmenu[4].SelectFunc = NULL;
    if (ctfgame.match == MATCH_SETUP) {
        adminmenu[3].text = "Force start match";
        adminmenu[3].SelectFunc = CTFAdmin_MatchSet;
        adminmenu[4].text = "Reset to pickup mode";
        adminmenu[4].SelectFunc = CTFAdmin_Reset;
    } else if (ctfgame.match == MATCH_GAME || ctfgame.match == MATCH_PREGAME) {
        adminmenu[3].text = "Cancel match";
        adminmenu[3].SelectFunc = CTFAdmin_MatchSet;
    } else if (ctfgame.match == MATCH_NONE && competition->value) {
        adminmenu[3].text = "Switch to match mode";
        adminmenu[3].SelectFunc = CTFAdmin_MatchMode;
    }

//  if (ent->client->ctf_menu)
//      ctf_PMenu_Close(ent->client->ctf_menu);

    ctf_PMenu_Open(ent, adminmenu, -1, sizeof(adminmenu) / sizeof(ctf_pmenu_t), NULL);
}

void CTFAdmin(edict_t *ent)
{
    char text[1024];

    if (!allow_admin->value) {
        gi.cprintf(ent, PRINT_HIGH, "Administration is disabled\n");
        return;
    }

    // A login, and no password oracle (R-SEC-12): an admin can boot players,
    // warp the map and rewrite dmflags, and unthrottled this tested the
    // password eight times a packet.  An attempt inside the backoff is refused
    // unread, and starts no election either, because unread it is not known to
    // be wrong; a wrong one costs the connection time and then asks for the
    // vote, as Threewave's did.
    if (gi.argc() > 1 && admin_password->string && *admin_password->string &&
        !ent->client->resp.admin) {
        if (G_LoginThrottled(ent)) {
            gi.cprintf(ent, PRINT_HIGH, "Wait a moment before trying again.\n");
            return;
        }
        if (strcmp(admin_password->string, gi.argv(1)) == 0) {
            G_LoginSucceeded(ent);
            ent->client->resp.admin = true;
            gi.bprintf(PRINT_HIGH, "%s has become an admin.\n", ent->client->pers.netname);
            gi.cprintf(ent, PRINT_HIGH, "Type 'admin' to access the adminstration menu.\n");
        } else
            G_LoginFailed(ent);
    }

    if (!ent->client->resp.admin) {
        Q_snprintf(text, sizeof(text), "%s has requested admin rights.",
                   ent->client->pers.netname);
        CTFBeginElection(ent, ELECT_ADMIN, text);
        return;
    }

    if (ent->client->ctf_menu)
        ctf_PMenu_Close(ent);

    CTFOpenAdminMenu(ent);
}

/*----------------------------------------------------------------*/

void CTFStats(edict_t *ent)
{
    int i, e;
    ghost_t *g;
    char st[80];
    char text[1024];
    edict_t *e2;

    *text = 0;
    if (ctfgame.match == MATCH_SETUP) {
        for (i = 1; i <= game.maxclients; i++) {
            e2 = g_edicts + i;
            if (!e2->inuse)
                continue;
            if (!e2->client->resp.ready && e2->client->resp.ctf_team != CTF_NOTEAM) {
                Q_snprintf(st, sizeof(st), "%s is not ready.\n", e2->client->pers.netname);
                if (strlen(text) + strlen(st) < sizeof(text) - 50)
                    Q_strlcat(text, st, sizeof(text));
            }
        }
    }

    for (i = 0, g = ctfgame.ghosts; i < MAX_CLIENTS; i++, g++)
        if (g->ent)
            break;

    if (i == MAX_CLIENTS) {
        if (*text)
            gi.cprintf(ent, PRINT_HIGH, "%s", text);
        gi.cprintf(ent, PRINT_HIGH, "No statistics available.\n");
        return;
    }

    Q_strlcat(text, "  #|Name            |Score|Kills|Death|BasDf|CarDf|Effcy|\n", sizeof(text));

    for (i = 0, g = ctfgame.ghosts; i < MAX_CLIENTS; i++, g++) {
        if (!*g->netname)
            continue;

        if (g->deaths + g->kills == 0)
            e = 50;
        else
            e = g->kills * 100 / (g->kills + g->deaths);
        Q_snprintf(st, sizeof(st), "%3d|%-16.16s|%5d|%5d|%5d|%5d|%5d|%4d%%|\n",
                   g->number,
                   g->netname,
                   g->score,
                   g->kills,
                   g->deaths,
                   g->basedef,
                   g->carrierdef,
                   e);
        if (strlen(text) + strlen(st) > sizeof(text) - 50) {
            Q_strlcat(text, "And more...\n", sizeof(text));
            gi.cprintf(ent, PRINT_HIGH, "%s", text);
            return;
        }
        Q_strlcat(text, st, sizeof(text));
    }
    gi.cprintf(ent, PRINT_HIGH, "%s", text);
}

void CTFPlayerList(edict_t *ent)
{
    int i;
    char st[80];
    char text[1400];
    edict_t *e2;

#if 0
    *text = 0;
    if (ctfgame.match == MATCH_SETUP) {
        for (i = 1; i <= game.maxclients; i++) {
            e2 = g_edicts + i;
            if (!e2->inuse)
                continue;
            if (!e2->client->resp.ready && e2->client->resp.ctf_team != CTF_NOTEAM) {
                Q_snprintf(st, sizeof(st), "%s is not ready.\n", e2->client->pers.netname);
                if (strlen(text) + strlen(st) < sizeof(text) - 50)
                    Q_strlcat(text, st, sizeof(text));
            }
        }
    }
#endif

    // number, name, connect time, ping, score, admin

    *text = 0;
    for (i = 1; i <= game.maxclients; i++) {
        e2 = g_edicts + i;
        if (!e2->inuse)
            continue;

        Q_snprintf(st, sizeof(st), "%3d %-16.16s %02d:%02d %4d %3d%s%s\n",
                   i,
                   e2->client->pers.netname,
                   (level.framenum - e2->client->resp.enterframe) / 600,
                   ((level.framenum - e2->client->resp.enterframe) % 600) / 10,
                   e2->client->ping,
                   e2->client->resp.score,
                   (ctfgame.match == MATCH_SETUP || ctfgame.match == MATCH_PREGAME) ?
                   (e2->client->resp.ready ? " (ready)" : " (notready)") : "",
                   e2->client->resp.admin ? " (admin)" : "");

        if (strlen(text) + strlen(st) > sizeof(text) - 50) {
            Q_strlcat(text, "And more...\n", sizeof(text));
            gi.cprintf(ent, PRINT_HIGH, "%s", text);
            return;
        }
        Q_strlcat(text, st, sizeof(text));
    }
    gi.cprintf(ent, PRINT_HIGH, "%s", text);
}

void CTFWarp(edict_t *ent)
{
    char text[1024];
    char *mlist, *token;
    static const char *seps = " \t\n\r";

    if (gi.argc() < 2) {
        gi.cprintf(ent, PRINT_HIGH, "Where do you want to warp to?\n");
        gi.cprintf(ent, PRINT_HIGH, "Available levels are: %s\n", warp_list->string);
        return;
    }

    // G_CopyString, not strdup: the frees below are gi.TagFree, and the pair has
    // to match.  An earlier pass here converted the frees to the game import and
    // left the allocation on libc, which is undefined behaviour on the first
    // `warp` -- introduced by the merge, not inherited.
    mlist = G_CopyString(warp_list->string);

    token = strtok(mlist, seps);
    while (token != NULL) {
        if (Q_stricmp(token, gi.argv(1)) == 0)
            break;
        token = strtok(NULL, seps);
    }

    if (token == NULL) {
        gi.cprintf(ent, PRINT_HIGH, "Unknown CTF level.\n");
        gi.cprintf(ent, PRINT_HIGH, "Available levels are: %s\n", warp_list->string);
        gi.TagFree(mlist);
        return;
    }

    gi.TagFree(mlist);

    if (ent->client->resp.admin) {
        gi.bprintf(PRINT_HIGH, "%s is warping to level %s.\n",
                   ent->client->pers.netname, gi.argv(1));
        Q_strlcpy(level.forcemap, gi.argv(1), sizeof(level.forcemap));
        G_EndLevel();
        return;
    }

    Q_snprintf(text, sizeof(text), "%s has requested warping to level %s.",
               ent->client->pers.netname, gi.argv(1));
    if (CTFBeginElection(ent, ELECT_MAP, text))
        Q_strlcpy(ctfgame.elevel, gi.argv(1), sizeof(ctfgame.elevel));
}

void CTFBoot(edict_t *ent)
{
    int i;
    edict_t *targ;
    char text[80];

    if (!ent->client->resp.admin) {
        gi.cprintf(ent, PRINT_HIGH, "You are not an admin.\n");
        return;
    }

    if (gi.argc() < 2) {
        gi.cprintf(ent, PRINT_HIGH, "Who do you want to kick?\n");
        return;
    }

    // `||`: Threewave's `&&` asked for a character below '0' and above '9' at
    // once, so a name went on to atoi and was told "Invalid player number".
    if (*gi.argv(1) < '0' || *gi.argv(1) > '9') {
        gi.cprintf(ent, PRINT_HIGH, "Specify the player number to kick.\n");
        return;
    }

    i = atoi(gi.argv(1));
    if (i < 1 || i > game.maxclients) {
        gi.cprintf(ent, PRINT_HIGH, "Invalid player number.\n");
        return;
    }

    targ = g_edicts + i;
    if (!targ->inuse) {
        gi.cprintf(ent, PRINT_HIGH, "That player number is not connected.\n");
        return;
    }

    // A bot is a client only the game knows about, and the engine's `kick`
    // answers a slot it has no client in with "Client slot N is not active"
    // on the server console -- the bot stayed and the admin was told nothing.
    // It leaves through the bot layer's `removebot`, by name, as tourney's
    // kick vote sends it (OSP_kick_vote).
    if (targ->flags & FL_BOTCLIENT) {
        BotServerCommand("sv", "removebot", targ->client->pers.netname, NULL);
        return;
    }

    Q_snprintf(text, sizeof(text), "kick %d\n", i - 1);
    gi.AddCommandString(text);
}

void CTFSetPowerUpEffect(edict_t *ent, int def)
{
    if (ent->client->resp.ctf_team == CTF_TEAM1)
        ent->s.effects |= EF_PENT; // red
    else if (ent->client->resp.ctf_team == CTF_TEAM2)
        ent->s.effects |= EF_QUAD; // red
    else
        ent->s.effects |= def;
}


/*--------------------------------------------------------------------------*/
//
// The ctf row of the ruleset dispatch.  Four rows filled, two inherited.
// Everything else CTF changes about a shared function is a gated inline test
// at the site: a hook is for where a ruleset *replaces* the implementation,
// and these four are the places it does.
//

// CheckRules.  CTF's own rules run first and can end the level on their own
// (capturelimit outside match mode, and the match state machine); a running
// match suppresses fraglimit and timelimit entirely, which is why this is a
// replaced row rather than an extra test inside CheckDMRules.
static void ctf_CheckRules(void)
{
    if (level.intermission_framenum)
        return;

    if (CTFCheckRules()) {
        G_EndLevel();
        return;
    }

    if (CTFInMatch())
        return;         // no fraglimit or timelimit in match mode

    // Mechanically: CTFCheckRules is called above unconditionally, before
    // this line, so capturelimit ends a public game whether or not fraglimit
    // is set -- the 1999 module asked it only inside `if (fraglimit->value)`,
    // and the fix is structural here rather than a patched `if`.  Not in
    // match mode: CTFCheckRules returns from its match branch before the
    // capturelimit test, as Threewave's does, because a match is timed by
    // `matchtime` and ends in CTFEndMatch (R-CTF-2).
    CheckDMRules();
}

// Spawn selection.  CTF picks the spawn from the scoring team's own
// info_player_team* set, so it replaces the row rather than adjusting it.
static bool ctf_SelectSpawnPoint(edict_t *ent, vec3_t origin, vec3_t angles)
{
    edict_t *spot = SelectCTFSpawnPoint(ent);

    if (!spot) {
        // A CTF map with no team spawn points, or a DM map loaded under ctf.
        // Falling back is better than gi.error: the boot matrix runs ctf
        // on maps that have never seen a flag.
        return SelectSpawnPoint(ent, origin, angles);
    }

    VectorCopy(spot->s.origin, origin);
    VectorCopy(spot->s.angles, angles);
    // Threewave never refuses a spot: the refusal is tourney's alone, and
    // the fall-through above can only reach it under a ruleset that is not this
    // one.
    return true;
}

// Intermission.  CTF has to total the captures before the scoreboard is built,
// because SetCTFStats blinks the winning team's header from those totals.
static void ctf_BeginIntermission(edict_t *targ)
{
    CTFCalcScores();
    BeginIntermission(targ);
}

const ruleset_ops_t ops_ctf = {
    .name              = "ctf",
    .CheckRules        = ctf_CheckRules,
    .EndLevel          = NULL,      // EndDMLevel, plus level.forcemap
    .ScoreboardMessage = CTFScoreboardMessage,
    .BeginIntermission = ctf_BeginIntermission,
    .SelectSpawnPoint  = ctf_SelectSpawnPoint,
    .ClientPlaced      = NULL,      // CTFStartClient runs before placement
};
