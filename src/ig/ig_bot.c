/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_bot.c -- what the instagib fork tells the Quake III brain (IG-6).
//
// Pushed with the ruleset's own libvars (bl_main.c, BotRulesetLibVars), so at
// library init -- before the map, and so the AAS file, is loaded -- and every
// frame after, like `usehook`.  Only to the Quake III botlib: these are the
// fork's libvars and Q3's own bot_* switches, which Gladiator does not have.
//
//   ig_bothook       0   1: Q3 bots use the offhand hook on grapple routes,
//                        when the hook is on (OSP rulesets, hook_enable)
//   ig_bothook_cost  150 the fixed cost of a grapple route, in 1/100 s of
//                        route time (bspc bakes in 500); read at map load
//   ig_botplan       0   1: the movement layer (IG-40 and the behaviours
//                        folded into it in ig-0.5: IG-28, 31, 32, 35, 36, 38, 42)
//   ig_botnav        0   1: the map-knowledge layer (IG-43, 44, 46)
//   ig_botctf        ""  "name value ...": the CTF bots' brain switches (IG-57
//                        on), set by the server repo's groups/ctf.cfg -- the
//                        tested set, one place to read what is on
//   ig_botlibvars    ""  "name value name value ...": any further libvars for
//                        the Q3 brain, pushed after the above (it wins).  For
//                        tuning, A/B tests and logs (igbench --set
//                        ig_botlibvars ...), not play
//
// With ig_bothook 0 the brain gets its own defaults back (bot_grapple 0,
// offhandgrapple 0, no hook detection, the AAS file's costs): upstream.

#include "g_local.h"
#include "bot/bl_main.h"
#include "bot/bl_botlib.h"
#include "ig/ig.h"

// "name value name value ...": each pair to the Q3 brain as a libvar
static void IG_BotPushPairs(struct bot_library_s *lib, const char *pairs)
{
    char buf[MAX_STRING_CHARS], *name, *value;
    const char *p = buf;

    Q_strlcpy(buf, pairs, sizeof(buf));
    while ((name = COM_Parse(&p)) && *name) {
        char n[MAX_QPATH];

        Q_strlcpy(n, name, sizeof(n));
        value = COM_Parse(&p);
        if (!*value)
            break;
        lib->funcs.BotLibVarSet(n, value);
    }
}

void IG_BotLibVars(struct bot_library_s *lib)
{
    cvar_t *on = gi.cvar("ig_bothook", "0", 0);
    cvar_t *cost = gi.cvar("ig_bothook_cost", "150", 0);
    bool use, plan, nav, ctfhook;

    if (!lib || !lib->botlib || Q_stricmp(lib->botlib->id, "q3"))
        return;
    // OSP's hook (`hook`/`unhook`) and CTF's offhand grapple (`hookon`/`hookoff`,
    // since 2026-11-29); arena's is later work.
    // CTF's offhand grapple too (CTF-PLAN.md step 3): `hookon`/`hookoff`, its speeds
    ctfhook = G_Ruleset() == RULESET_CTF && gi.cvar("ctf_hook", "1", 0)->value != 0;   // g_ctf.c's default
    use = on->value != 0 && (BotTourneyHook() || ctfhook);
    // ig-0.5: two layers.  ig_botplan, the movement: the planner (with or
    // without the hook: without it, runs and strafe hops only), its hook moves
    // when the bots have the hook, and the parts that need none (strafe
    // chains, landing hops, pad bounce, item pads) either way.  ig_botnav, the
    // map knowledge: gap jumps, fair roam goals, and pad routes with the hook.
    // Each folded behaviour keeps its brain libvar as a kill switch: they are
    // pushed here, and ig_botlibvars, pushed last, wins ("ig_strafeplan 0").
    IG_RolePicksLibVar(lib);   // IG-62: the humans' chosen CTF roles
    plan = gi.cvar("ig_botplan", "0", 0)->value != 0;
    nav = gi.cvar("ig_botnav", "0", 0)->value != 0;

    lib->funcs.BotLibVarSet("bot_grapple", use ? "1" : "0");
    lib->funcs.BotLibVarSet("offhandgrapple", use ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_hookdetect", use ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_rs_startgrapple", use ? cost->string : "0");
    // IG-10: a hook mid-fight
    lib->funcs.BotLibVarSet("ig_fighthook", use && gi.cvar("ig_botfighthook", "0", 0)->value ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_padhook", use && gi.cvar("ig_botpadhook", "0", 0)->value ? "1" : "0");   // IG-13
    lib->funcs.BotLibVarSet("ig_affinity", gi.cvar("ig_botaffinity", "0", 0)->value ? "1" : "0");   // IG-21
    lib->funcs.BotLibVarSet("ig_peace", gi.cvar("ig_botpeace", "0", 0)->value ? "1" : "0");   // IG-27
    lib->funcs.BotLibVarSet("ig_walkway", gi.cvar("ig_botwalkway", "0", 0)->value ? "1" : "0");   // IG-29
    lib->funcs.BotLibVarSet("ig_movedebug", gi.cvar("ig_movedebug", "0", 0)->string);   // diagnostic: log seek moves
    lib->funcs.BotLibVarSet("ig_funcwall", plan ? "1" : "0");   // IG-35, folded into ig_botplan
    lib->funcs.BotLibVarSet("ig_padbounce", plan ? "1" : "0");   // IG-42, folded into ig_botplan
    lib->funcs.BotLibVarSet("ig_roamgoal", nav ? "1" : "0");   // IG-44, folded into ig_botnav
    lib->funcs.BotLibVarSet("ig_platarea", nav ? "1" : "0");   // a plat below its top is not its top yet (ig_botnav)
    lib->funcs.BotLibVarSet("ig_shaftdrop", nav ? "1" : "0");   // drops into lift shafts at a real price (ig_botnav); read at map load
    lib->funcs.BotLibVarSet("ig_shafthook", nav ? "1" : "0");   // and the hook back up out of them (ig_botnav); read at map load
    lib->funcs.BotLibVarSet("ig_waterjumpfix", nav ? "1" : "0");   // water jumps that go down taken out (ig_botnav); read at map load
    lib->funcs.BotLibVarSet("ig_gapjumps", nav ? "1" : "0");   // IG-46, folded into ig_botnav; read at map load
    lib->funcs.BotLibVarSet("ig_fastjumps", nav ? "1" : "0");   // IG-47, folded into ig_botnav (ig-0.5); read at map load
    lib->funcs.BotLibVarSet("ig_ladder", gi.cvar("ig_botladder", "0", 0)->value ? "1" : "0");   // Q2 ladders: face them, 45 deg (every mode)
    lib->funcs.BotLibVarSet("ig_arm", gi.cvar("ig_botarm", "0", 0)->value ? "1" : "0");   // B2: arm up, fight only when armed (full-weapons modes)
    lib->funcs.BotLibVarSet("ig_prefiredrill", gi.cvar("ig_prefiredrill", "0", 0)->value ? "1" : "0");   // the pre-fire drill (ig_prefiredrill.c)
    lib->funcs.BotLibVarSet("ig_armdrill", gi.cvar("ig_armdrill", "0", 0)->value ? "1" : "0");   // the re-arm drill: back to the flag once armed (ig_armdrill.c)
    lib->funcs.BotLibVarSet("ig_chasebrain", gi.cvar("ig_chasebrain", "0", 0)->value ? "1" : "0");   // the brain's status for chase cameras (ig_hud.c)
    lib->funcs.BotLibVarSet("ig_weaponstay", gi.cvar("ig_botarm", "0", 0)->value && ((int)dmflags->value & DF_WEAPONS_STAY) ? "1" : "0");   // B2: a held weapon is no item to fetch when weapons stay
    lib->funcs.BotLibVarSet("ig_swimfire", nav && gi.cvar("ig_botswimfire", "1", 0)->value ? "1" : "0");   // a swimming bot aims and fires in a retreat or an item grab (ig_botnav)
    lib->funcs.BotLibVarSet("ig_weapkeep", gi.cvar("ig_botarm", "0", 0)->value ? "1" : "0");   // B2: no weapon flip-flopping, with ig_botarm
    lib->funcs.BotLibVarSet("ig_armclaim", gi.cvar("ig_botarm", "0", 0)->value ? "1" : "0");   // B2: an arm item a teammate is on its way to is left to it, with ig_botarm
    lib->funcs.BotLibVarSet("ig_memsee", gi.cvar("ig_botarm", "0", 0)->value ? "1" : "0");   // B3: the players a bot sees, into its memory, with ig_botarm
    lib->funcs.BotLibVarSet("ig_dash", gi.cvar("ig_botarm", "0", 0)->value ? "1" : "0");   // B3: the capture dash, with ig_botarm
    // Falling damage for the planner's price (fall damage 2026-11-29): on when the
    // mode has it (P_FallingDamage); CTF's grapple spares a landing made hooked or
    // within two frames of the let-go, so a hook down is a safe way down there.
    lib->funcs.BotLibVarSet("ig_falldamage", !G_IsCampaign() && !((int)dmflags->value & DF_NO_FALLING) ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_hookfallsafe", ctfhook ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_highground", nav ? "1" : "0");   // idle bots take the high ground (from IG-7), ig_botnav
    lib->funcs.BotLibVarSet("ig_padreach", use && nav ? "1" : "0");   // IG-43, folded into ig_botnav; read at map load
    lib->funcs.BotLibVarSet("ig_paddrill", gi.cvar("ig_paddrill", "0", 0)->string);   // IG-43: the pad drill (a testing aid)
    // IG-37: the climb drill (a testing aid): mode, tries per route, aim, pause, and the point for mode 2
    {
        float pt[3] = { 0, 0, 0 };
        int rn = 0;
        const char *dp = gi.cvar("ig_drillpoint", "0 0 0", 0)->string;
        if (dp[0] == 'r')
            rn = atoi(dp + 1);      // "r3059": that route
        else
            sscanf(dp, "%f %f %f", &pt[0], &pt[1], &pt[2]);
        lib->funcs.BotLibVarSet("ig_drillreach", va("%d", rn));
        lib->funcs.BotLibVarSet("ig_drill", use ? gi.cvar("ig_drill", "0", 0)->string : "0");
        lib->funcs.BotLibVarSet("ig_drilltries", gi.cvar("ig_drilltries", "10", 0)->string);
        lib->funcs.BotLibVarSet("ig_drillaim", gi.cvar("ig_drillaim", "0 1", 0)->string);
        lib->funcs.BotLibVarSet("ig_drillpause", gi.cvar("ig_drillpause", "0.3", 0)->string);
        lib->funcs.BotLibVarSet("ig_drillx", va("%.0f", pt[0]));
        lib->funcs.BotLibVarSet("ig_drilly", va("%.0f", pt[1]));
        lib->funcs.BotLibVarSet("ig_drillz", va("%.0f", pt[2]));
        {
            int part = 0, parts = 1;
            sscanf(gi.cvar("ig_drillpart", "0/1", 0)->string, "%d/%d", &part, &parts);
            lib->funcs.BotLibVarSet("ig_drillpart", va("%d", part));
            lib->funcs.BotLibVarSet("ig_drillparts", va("%d", parts));
        }
    }
    // IG-32: climb grapples let go over the ledge (brain bits: 2; 1 fire on the run, experimental), folded into ig_botplan
    lib->funcs.BotLibVarSet("ig_climbrun", use && plan ? "2" : "0");
    // IG-36: climbs hook the frame of the opening and air-strafe to the landing's middle, folded into ig_botplan
    lib->funcs.BotLibVarSet("ig_climbaim", use && plan ? "1" : "0");
    lib->funcs.BotLibVarSet("ig_climbland", use && plan ? "1" : "0");
    // IG-34: the live hook's speeds, so the brain times its hooks for the style in use
    lib->funcs.BotLibVarSet("ig_hookfly", va("%d", IG_HookFlySpeed(ctfhook ? CTF_GRAPPLE_SPEED : (int)gi.cvar("hook_speed", "1600", 0)->value)));
    lib->funcs.BotLibVarSet("ig_hookpull", va("%d", IG_HookPullSpeed(ctfhook ? CTF_GRAPPLE_PULL_SPEED : (int)gi.cvar("hook_pullspeed", "1000", 0)->value)));
    // IG-40: the movement planner in place of the trick-by-trick movement
    lib->funcs.BotLibVarSet("ig_plan", plan ? "1" : "0");   // with or without the hook: no hook, no hook options (bot_grapple)
    // ...which simulates the game's half of strafe chains (IG-31): the landing hop, folded into ig_botplan
    lib->funcs.BotLibVarSet("ig_jumpland", plan ? "1" : "0");
    // IG-48 (trial): climbs as planner moves, with the hook
    lib->funcs.BotLibVarSet("ig_planclimb", use && plan ? "1" : "0");   // IG-48, folded into ig_botplan (ig-0.5)
    lib->funcs.BotLibVarSet("ig_hookstyle", IG_HookType() == IG_HOOK_LMCTF ? "1" : "0");  // IG-40: the pull the planner simulates
    lib->funcs.BotLibVarSet("ig_slingup", IG_HookType() == IG_HOOK_LMCTF ? "100" : "0");   // IG-34: LMCTF slings hook up
    // the server's hook_sky, for the lava escape (IG-9)
    lib->funcs.BotLibVarSet("ig_hooksky", !ctfhook && IG_HookSky((int)gi.cvar("hook_sky", "0", 0)->value) ? "1" : "0");   // IG-34: per style; Threewave's never takes the sky
    if (use) {
        lib->funcs.BotLibVarSet("cmd_grappleon", ctfhook ? "hookon" : IG_HOOKON);
        lib->funcs.BotLibVarSet("cmd_grappleoff", ctfhook ? "hookoff" : IG_HOOKOFF);
    }
    IG_BotPushPairs(lib, gi.cvar("ig_botctf", "", 0)->string);      // the CTF bots' switches (groups/ctf.cfg)
    IG_BotPushPairs(lib, gi.cvar("ig_botlibvars", "", 0)->string);  // tests and logs, pushed last: it wins
}

/*
IG-14: `ig_botstrafehack 1`. Quake II locks the jump for 144-200 ms after a
landing faster than 200 u/s (PMF_TIME_LAND), and ground friction takes ~60% of
the speed in that time. Q2PRO lifts the lock for its own and R1Q2 clients
(sv_strafejump_hack, pmoveParams_t.strafehack: the flag is never set) -- but
a bot is no client connection: its pmove runs with the server's default
parameters, lock on. A person on Q2PRO kept a slingshot's momentum through
the landing; a bot lost it (975 u/s let go, 330 at the next hop). This
clears the flag before a bot's pmove, which is what strafehack amounts to.
*/
/*
IG-31: the landing hop (folded into `ig_botplan` in ig-0.5). Billy presses jump just before he lands while strafe
jumping, so he takes off again on the first ground frame and friction never
touches him. A bot cannot hold jump: the botlib drops it every other frame
(be_ea.c ACTION_JUMPEDLASTFRAME), so a jump asked for in the air may be off on
the landing frame. A bot that asked for jump in the air in the last two frames
keeps it held until it lands. Airborne jumps do nothing in Quake II (PM_CheckJump
needs ground), and PMF_JUMP_HELD is only set by a jump, so the held jump fires on
the landing.
*/
static int ig_airjump[MAX_CLIENTS];

void IG_BotPmove(edict_t *ent, pmove_state_t *s, usercmd_t *cmd)
{
    static cvar_t *hack, *jumpland;
    int n = (int)(ent - g_edicts) - 1;

    if (!hack) {
        hack = gi.cvar("ig_botstrafehack", "0", 0);
        jumpland = gi.cvar("ig_botplan", "0", 0);
    }
    if (jumpland->integer && (ent->flags & FL_BOT) && n >= 0 && n < MAX_CLIENTS) {
        if (ent->groundentity || ent->client->ctf_grapple)
            ig_airjump[n] = 0;
        else if (cmd->upmove > 0)
            ig_airjump[n] = level.framenum;
        else if (ig_airjump[n] && level.framenum - ig_airjump[n] <= 2 && ig_airjump[n] <= level.framenum)
            cmd->upmove = 400;
    }
    if (!hack->integer || !(ent->flags & FL_BOT) || !(s->pm_flags & PMF_TIME_LAND))
        return;
    s->pm_flags &= ~PMF_TIME_LAND;
    if (!(s->pm_flags & (PMF_TIME_WATERJUMP | PMF_TIME_TELEPORT)))
        s->pm_time = 0;
}

/*
=================
IG_BotUnstuck  (IG-30, `ig_botunstuck`)

A bot that is stuck for good is put back at a spawn point, frags untouched:
  - inside something solid for a second: q2dm1pro's lift rises into a
    player-clip lid that covers all of its top but a strip at the south edge,
    so a bot riding in the middle ends up in the clip, where pmove cannot move
    it, and rides up and down with the lift for the rest of the map;
  - or not moved more than 16 units across the floor in ig_botunstuck_time
    seconds (10) while asking to walk, and not on the hook.
From ClientThink after the pmove, for bots only.  0 = upstream.
=================
*/
#define IG_UNSTUCK_RANGE    16.0f
#define IG_UNSTUCK_SOLID    (1 * BASE_FRAMERATE)

static struct {
    int     frame;      // the frame of the last check, to spot respawns and new maps
    int     since;      // when it settled at `at`
    int     solid;      // when it was first found in solid, 0 if it is not
    vec3_t  at;
} ig_stuck[MAX_CLIENTS];

/*
IG_DrillCommand (IG-37): the brain's climb drill asks for its bot to be put at
a route's start: "igdrillpos x y z yaw". Taken only while ig_drill is on, and
only from a bot. true when the command was this one.
*/
bool IG_DrillCommand(edict_t *ent)
{
    vec3_t  origin, angles = { 0, 0, 0 };
    int     i;

    if (Q_stricmp(gi.argv(0), "igdrillpos"))
        return false;
    if ((!gi.cvar("ig_drill", "0", 0)->integer && !gi.cvar("ig_paddrill", "0", 0)->integer) || !ent->client || !(ent->flags & FL_BOT) || ent->health <= 0)
        return true;
    // one argument, "x_y_z_yaw": a bot command reaches the game with its first argument only
    if (sscanf(gi.argv(1), "%f_%f_%f_%f", &origin[0], &origin[1], &origin[2], &angles[YAW]) != 4)
        return true;
    if (gi.cvar("ig_movedebug", "0", 0)->integer) {
        int inuse = 0, k;
        const char *last = "?";
        for (k = 1; k < globals.num_edicts; k++)
            if (g_edicts[k].inuse) {
                inuse++;
                last = g_edicts[k].classname ? g_edicts[k].classname : "?";
            }
        gi.dprintf("igdrillpos %d to %.0f %.0f %.0f from %.0f %.0f %.0f edicts %d/%d last %s\n", (int)(ent - g_edicts) - 1,
                   origin[0], origin[1], origin[2], ent->s.origin[0], ent->s.origin[1], ent->s.origin[2],
                   inuse, globals.num_edicts, last);
    }
    IG_CapTimeVoid(ent);    // IG-52: a teleported carry stays off the fastest-capture table
    G_PlayerResetGrapple(ent);
    gi.unlinkentity(ent);
    VectorCopy(origin, ent->s.origin);
    VectorCopy(origin, ent->s.old_origin);
    VectorClear(ent->velocity);
    VectorClear(ent->client->oldvelocity);
    ent->groundentity = NULL;
    ent->client->ps.pmove.pm_time = 50 >> PM_TIME_SHIFT;
    ent->client->ps.pmove.pm_flags |= PMF_TIME_TELEPORT;
    ent->s.event = EV_PLAYER_TELEPORT;
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(angles[i] - ent->client->resp.cmd_angles[i]);
    VectorCopy(angles, ent->s.angles);
    VectorCopy(angles, ent->client->ps.viewangles);
    VectorCopy(angles, ent->client->v_angle);
    gi.linkentity(ent);
    return true;
}

/*
IG_Respot: puts a live player at a spawn point the ruleset picks, like a
teleporter (flash, hook let go, velocity cleared), frags untouched. Never onto
someone: up to three picks, false if all were taken. For IG-30 (stuck bots) and
IG-33 (lava and pit rescue).
*/
bool IG_Respot(edict_t *ent, const char *why)
{
    vec3_t  origin, angles;
    trace_t tr;
    int     i, tries;

    for (tries = 0; tries < 3; tries++) {
        if (!G_SelectSpawnPoint(ent, origin, angles))
            return false;
        origin[2] += 10;    // as PutClientInServer places a body ("make sure off ground")
        tr = gi.trace(origin, ent->mins, ent->maxs, origin, ent, MASK_PLAYERSOLID);
        if (!tr.startsolid)
            break;
    }
    if (tries == 3)
        return false;
    gi.dprintf("ig: respot %d %s at %.0f %.0f %.0f\n", (int)(ent - g_edicts) - 1, why,
               ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);

    IG_CapTimeVoid(ent);    // IG-52: a teleported carry stays off the fastest-capture table
    G_PlayerResetGrapple(ent);
    gi.unlinkentity(ent);
    VectorCopy(origin, ent->s.origin);
    VectorCopy(origin, ent->s.old_origin);
    VectorClear(ent->velocity);
    VectorClear(ent->client->oldvelocity);  // or the landing check turns the teleport event into a footstep
    ent->groundentity = NULL;
    ent->client->ps.pmove.pm_time = 160 >> PM_TIME_SHIFT;
    ent->client->ps.pmove.pm_flags |= PMF_TIME_TELEPORT;
    ent->s.event = EV_PLAYER_TELEPORT;
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(angles[i] - ent->client->resp.cmd_angles[i]);
    VectorCopy(angles, ent->s.angles);
    VectorCopy(angles, ent->client->ps.viewangles);
    VectorCopy(angles, ent->client->v_angle);
    gi.linkentity(ent);
    return true;
}

/*
Freeing a stuck bot: a teleport to a spawn point, except in CTF, where a
teleport would carry a flag (or a defender) out of trouble for free. There the
bot dies as by `kill`: it respawns the normal way and a flag it carried drops
where it was stuck.

TEMPORARY (Billy, 2026-11-29): the kill is a stopgap until bots free
themselves -- on their own, and when two bots block each other (a ladder, a
doorway). The aim is that this watchdog never fires; then the CTF kill goes.
*/
static void IG_UnstuckBot(edict_t *ent, const char *why)
{
    if (G_Ruleset() == RULESET_CTF) {
        gi.dprintf("ig: unstuck %s by death (%s, CTF) at %.0f %.0f %.0f\n", ent->client->pers.netname, why,
                   ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
        ent->flags &= ~FL_GODMODE;
        ent->health = 0;
        meansOfDeath = MOD_SUICIDE;
        {
            vec3_t at;
            VectorCopy(ent->s.origin, at);
            player_die(ent, ent, ent, 100000, at);
        }
        return;
    }
    IG_Respot(ent, why);
}

/*
A bot pinned on its own CTF grapple: pulling, and still for 1 s -> let go
(2026-11-29: on q2ctf1 a bot's LMCTF-style pull held it in the corner at the top of
the blue shaft for a minute; the brain's hook detection missed it, and the stuck
watchdog below spares a hooked bot). Game side, so it holds whatever the brain does.
*/
static int ig_pinned[MAX_CLIENTS];
static vec3_t ig_pinat[MAX_CLIENTS];

/* ...judged by ground covered, not speed: bots dragged along the floor at ~85 u/s,
 * bouncing on and off it, hung on for up to 3 minutes below q2ctf1's walkways */
static void IG_BotHookPinned(edict_t *ent, int n)
{
    if (!ent->client->ctf_grapple || ent->client->ctf_grapplestate < CTF_GRAPPLE_STATE_PULL) {
        ig_pinned[n] = 0;
        return;
    }
    if (!ig_pinned[n] || ig_pinned[n] > level.framenum || Distance(ent->s.origin, ig_pinat[n]) > 48) {
        ig_pinned[n] = level.framenum;
        VectorCopy(ent->s.origin, ig_pinat[n]);
        return;
    }
    if (level.framenum - ig_pinned[n] >= BASE_FRAMERATE * 3 / 2) {
        gi.dprintf("ig: hook pinned %d let go at %.0f %.0f %.0f\n", n, ent->s.origin[0], ent->s.origin[1], ent->s.origin[2]);
        CTFPlayerResetGrapple(ent);
        ig_pinned[n] = 0;
    }
}

void IG_BotUnstuck(edict_t *ent, const usercmd_t *ucmd)
{
    static cvar_t *on, *still;
    trace_t tr;
    float   dx, dy;
    int     n = (int)(ent - g_edicts) - 1;

    if (!on) {
        on = gi.cvar("ig_botunstuck", "0", 0);
        still = gi.cvar("ig_botunstuck_time", "10", 0);
    }
    if ((ent->flags & FL_BOT) && n >= 0 && n < MAX_CLIENTS && ent->health > 0 && !ent->deadflag)
        IG_BotHookPinned(ent, n);
    if (!on->integer || !(ent->flags & FL_BOT) || n < 0 || n >= MAX_CLIENTS ||
        ent->health <= 0 || ent->deadflag || ent->movetype == MOVETYPE_NOCLIP || G_IsObserver(ent))
        return;

    // a new body or a new map: start over
    if (ig_stuck[n].frame > level.framenum || ig_stuck[n].frame < level.framenum - 2) {
        ig_stuck[n].since = level.framenum;
        ig_stuck[n].solid = 0;
        VectorCopy(ent->s.origin, ig_stuck[n].at);
    }
    ig_stuck[n].frame = level.framenum;

    tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, ent->s.origin, ent, MASK_PLAYERSOLID);
    if (!tr.startsolid)
        ig_stuck[n].solid = 0;
    else if (!ig_stuck[n].solid)
        ig_stuck[n].solid = level.framenum;
    else if (level.framenum - ig_stuck[n].solid >= IG_UNSTUCK_SOLID) {
        IG_UnstuckBot(ent, "solid");
        ig_stuck[n].frame = -1;
        return;
    }

    dx = ent->s.origin[0] - ig_stuck[n].at[0];
    dy = ent->s.origin[1] - ig_stuck[n].at[1];
    if (dx * dx + dy * dy > IG_UNSTUCK_RANGE * IG_UNSTUCK_RANGE || ent->client->ctf_grapple ||
        (!ucmd->forwardmove && !ucmd->sidemove)) {
        ig_stuck[n].since = level.framenum;
        VectorCopy(ent->s.origin, ig_stuck[n].at);
    } else if (still->value > 0 && level.framenum - ig_stuck[n].since >= still->value * BASE_FRAMERATE) {
        IG_UnstuckBot(ent, "still");
        ig_stuck[n].frame = -1;
    }
}

/*
=================
IG_HazardRescue  (IG-33, `ig_lavarescue`)

Corkscrew's pit-fall recovery (Billy): a player who touches lava or slime, or
a trigger_hurt (pits, the void), is put back at a spawn point instead of
dying -- no death, no suicide, no frag lost. From T_Damage, before anything
is taken; true when the damage is cancelled. Any ruleset but the campaign;
people and bots alike.
=================
*/
bool IG_HazardRescue(edict_t *targ, int mod)
{
    static cvar_t *on;

    if (!on)
        on = gi.cvar("ig_lavarescue", "0", 0);
    if (!on->integer || G_IsCampaign() || !targ->client || targ->health <= 0 || targ->deadflag ||
        targ->movetype == MOVETYPE_NOCLIP || G_IsObserver(targ))
        return false;
    if (mod != MOD_LAVA && mod != MOD_SLIME && mod != MOD_TRIGGER_HURT)
        return false;
    return IG_Respot(targ, mod == MOD_LAVA ? "lava" : mod == MOD_SLIME ? "slime" : "pit");
}

/*
IG_HazardRescueEnter: from P_WorldEffects as a player first touches lava or
slime, before the splash sound: rescued there, only the teleport is heard.
*/
bool IG_HazardRescueEnter(edict_t *ent)
{
    if (!(ent->watertype & (CONTENTS_LAVA | CONTENTS_SLIME)))
        return false;
    if (!IG_HazardRescue(ent, (ent->watertype & CONTENTS_LAVA) ? MOD_LAVA : MOD_SLIME))
        return false;
    ent->client->old_waterlevel = 0;    // no splash-out sound on the next frame
    ent->flags &= ~FL_INWATER;
    return true;
}

// ig_botnav (kill switch ig_botswimsurface, 1): a bot afloat at the water's surface swims in 3D. The bot's move is made into keys with the view's
// pitch only when its origin is in water (bl_main.c BotSwimming); afloat at waist depth, origin just above the
// surface, the pitch was dropped and the down of a dive went with it (upmove = |forward z| x ...) -- bots that
// had to go under a lip from the surface pushed at the wall till the stuck kill (q2ctf1's middle pool, 2026-12-01)
bool IG_BotSwimmingAtSurface(const edict_t *bot)
{
    return gi.cvar("ig_botnav", "0", 0)->value != 0 && gi.cvar("ig_botswimsurface", "1", 0)->value != 0 && bot->waterlevel >= 2;
}
