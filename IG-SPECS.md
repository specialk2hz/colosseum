# IG specs -- the instagib fork

The fork's own requirements, numbered like upstream's `SPECS.md`. Each row: the requirement,
why, and how it is tested. Every switch defaults to upstream behaviour.

## Index: every IG number and where it stands (2026-12-08)

**The goal:** a Quake 2 instagib server whose bots move like a seasoned player (fast, varied, never
scripted-looking) without changing the other modes. New work is a switch, off by default, reset in
`colosseum/server.cfg`; a trial runs on 27913 only (`groups/trials.cfg`, at most about five open); once
Billy approves it, it ships in its feature group or is **folded** into one of the two bot layers.

**Layers (ig-0.5, Billy 2026-11-27):** `ig_botplan` -- the movement: the planner (IG-40) and what is
folded into it (IG-28, 31, 32, 35, 36, 38, 42); the planner runs with or without the hook (without
it: runs and strafe hops only, no hook options), the hook moves and climbs need the bots' hook. `ig_botnav` -- the map knowledge, read at map
load: IG-43 (with the hook), 44, 46. A folded behaviour has no switch of its own; it keeps its brain libvar
as a **kill switch** for tests, set with `ig_botlibvars` (pushed last, it wins):

**CTF (2026-12-07):** every CTF switch that is on lives in the server repo's `colosseum/groups/ctf.cfg` -- game cvars
and the brain switches in `ig_botctf` -- and 27914 runs from it; "on 27914" below means it is in that file. Logs and
test aids stay out of it (27914 adds them with `ig_botlibvars`).

| Kill switch (libvar, 0 = off) | Folded behaviour | IG |
|---|---|---|
| `ig_plan` | the planner itself, with the strafe chains (IG-31, 38) and affinity-weighted slingshots (IG-28) it does natively -- 0: the stock movement | 40 |
| `ig_jumpland` | the landing hop | 31 |
| `ig_climbrun` (2) | climbs let go over the ledge | 32 |
| `ig_funcwall` | func_wall item pads are floor | 35 |
| `ig_climbaim`, `ig_climbland` | climbs hook the frame, land in the middle | 36 |
| `ig_padbounce` | off a pad that bounces straight up | 42 |
| `ig_padreach`, `ig_roamgoal`, `ig_gapjumps` (`ig_gapjumpreprice`) | pad routes, fair roam goals, gap jumps | 43, 44, 46 |
| `ig_fastjumps` (`ig_fastjumplip` the lip slingshot, `ig_fastjumpchance` 0.5 the per-bot roll) | momentum jumps (map knowledge) | 47 |
| `ig_highground` (`ig_highgroundchance` 0.5) | idle bots take the high ground (map knowledge) | 7 |
| `ig_planclimb` (`ig_planclimblmctf` 1) | climbs as planner moves, fired on the run, both hooks (planner) | 48 |

Tuning values are not switches: their code defaults are the tuned values (27913's, folded in ig-0.5:
`ig_planpadsling 1`, `ig_planreleasewallmul 1.5`, `ig_planwallsoon 2`, `ig_repokill 0.2`,
`ig_repomisschance 0.5`, `ig_fighthookchance 0.25`, `ig_fighthookcooldown 4`); overrides belong in benches.
Proof of the fold (28 maps x 4 seeds, fighting): the folded build with `ig_botplan 1 ig_botnav 1` against the
pre-fold build with every trial switch and tuning value of 27913 -- all figures equal (frags 4.58/4.58,
329.0/329.0 u/s), no map significant.

**Removed in ig-0.5:** the trick-by-trick controllers the planner replaced (game_q3/ai_ig_sling.c 1826 ->
~1090 lines: IG-9 slingshots and chains, IG-17 pull hop, IG-20 stairwell hook, IG-31/38 strafe controller with
IG-11's straight strafe, IG-39 flight check) and IG-26's recorded routes (src/ig/ig_route.c, the route file and
`tools/route-extract.py`; Billy's recordings stay in work/); their switches gone (`ig_botsling`, `ig_botpullhop`,
`ig_botstairhook`, `ig_botarcsafe`, `ig_botroutes`, `ig_routechance`, `ig_routedebug`). First the planner was made
to run without the hook, so no-grapple modes do not lose the strafe chains: no grapple, 28 maps x 4, old strafe
controller vs planner -- 275 -> 298 u/s, time over 400 u/s 8.0 -> 14.6% (both significant), frags and suicides
level (stock: 263 u/s). With the hook, after the removal vs the original 27913 setup: all figures equal, no map
significant. Kept from ai_ig_sling.c: the pad approach and end-of-arc pad hook (IG-13), the lava escape, the
fight hook and reposition (IG-10), the walkway corridor (IG-29).

Status: **live** = on 27912 (pushed, `ig-0.4-speed` + IG-22..24) · **folded** = part of a layer, approved for ig-0.5 · **approved** = on in its group for ig-0.5 · **ready** = on in its group file,
committed locally, not pushed · **trial** = 0 in its group, on only on 27913 until Billy has played it ·
**WIP** = being built · **parked** = in the code, off, with a reason · **tool** = testing aid, never on in play.

Groups (the server repo's groups/*.cfg, since 2026-11-28): movement (bot movement, no hook needed) · hook
(everything the hook does) · instagib (instagib's game modifiers) · mod (part of the mod, on in every mode). Brain libvars are named without `bot` (`ig_botsling` -> `ig_sling`).

| IG | Switch | What | Group | Status | Measured / verdict |
|---|---|---|---|---|---|
| 1 | `ig_noblaster` | no blaster in the loadout | instagib.cfg | live | |
| 2 | server.cfg resets | leaving instagib restores stock rules | -- | live | |
| 3 | `nochat 1` | no bot chat | server.cfg | live | |
| 4, 12 | `sv igstats` | movement and fight counters | -- | live (tool) | |
| 5 | `tools/igbench.py` | seeded bot matches, compared | -- | tool | |
| 6 | `ig_bothook` | bots take hook climb routes | hook | live | hooks 0 -> 17/min |
| 7 | `ig_botroam` | hunt goals instead of random roaming | -- | retired, removed 2026-11-28 | no effect in DM |
| 8 | `ig_botrevenge` | grudge against a repeat killer | -- | retired, removed 2026-11-28 | trigger rule undecided (Billy) |
| 9 | `ig_botsling` | slingshots, chains | hook | retired (ig-0.5): the planner's | 9.1 slingshots/bot/min |
| 10 | `ig_botfighthook` | hook mid-fight, reposition | hook | live | |
| 11 | `ig_botstrafe 1` | straight strafe jumping | movement | retired, removed in ig-0.5 | no gain; replaced by IG-31 (`2`) |
| 13 | `ig_botpadhook` | Billy's jump-pad hook tricks | hook | live | variety, not speed |
| 14 | `ig_botstrafehack` | bots land like Q2PRO clients | movement | live | no change, parity |
| 15 | `ig_moverec` | record a player's movement | -- | tool | |
| 16 | -- | (number not used) | | | |
| 17 | `ig_botpullhop` | hop off the floor while pulled | hook | retired (ig-0.5): the planner's | 301 -> 313 u/s |
| 18, 19 | `ig_scoremap`, `ig_votemaplist` | map on scoreboard, vote map list | M | live | |
| 20 | `ig_botstairhook` | stairwell wall hook | hook | retired (ig-0.5): the planner's | |
| 21 | `ig_botaffinity` | hook affinity per character | hook | live | |
| 22, 23 | `ig_endvote`, `ig_menufast` | end-of-match map vote, fast menus | M | live | |
| 24 | `ig_nofallfx` | no landing dip or grunt | instagib | live | Billy: liked it |
| 25 | `ig_railsplash` | rail jumping (shooter only) | instagib | approved (ig-0.5) | Billy: approved it |
| 26 | `ig_botroutes` | replay recorded routes | -- | retired, removed in ig-0.5 | 0/12 finished; rework around hook events |
| 27 | `ig_botpeace` | bots only move | -- | tool | |
| 28 | `ig_botaffinitychance` | affinity = slingshot chance | hook | folded: ig_botplan | spread sd 1.43 -> 1.67 |
| 29 | `ig_botwalkway` | slingshots stay on walkways near lava | movement | approved, every mode (ig-0.5) | q2rdm11 lava 0.39 -> 0.23/min |
| 30 | `ig_botunstuck` | stuck bots back to a spawn point | movement | approved, every mode (ig-0.5) | fixes q2dm1pro lift trap |
| 31 | `ig_botstrafe 2`, `ig_botjumpland` | strafe-jump chains | movement | folded: ig_botplan | chains 7 -> 20%, >400 u/s 16 -> 19% |
| 32 | `ig_botclimbrun 2` | let go over the ledge | hook | folded: ig_botplan | hang 0.19 -> 0.06 s |
| 33 | `ig_lavarescue` | lava/pits respot, no frag lost | instagib | approved (ig-0.5) | q2rdm11 suicides 0.33 -> 0 |
| 34 | `hook_type`, `ig_hookvote` | LMCTF hook style, vote row | server.cfg | approved (ig-0.5; vote in hook.cfg) | LMCTF bots 238 -> 287 u/s |
| 35 | `ig_botfuncwall` | stand on func_wall pads, no circling | movement | folded: ig_botplan | circling 437 -> 311 |
| 36 | `ig_botclimbaim`, `ig_botclimbland` | climbs land in the middle; climb tables | hook | folded: ig_botplan | landed 88.5 -> 91.3%, centred 44 -> 59%; Billy: approved it |
| 37 | `ig_drill` | climb drill | -- | tool | |
| 38 | `ig_botstrafeplan` | strafe chains plan ahead | movement | folded: ig_botplan | q2rdm11 lava 0.52 -> 0.335/bot-min; >400 u/s -1 pt |
| 39 | `ig_botarcsafe` | flight check before let-go / hop | movement | retired, removed in ig-0.5 | neutral; replaced by the planner (IG-40) |
| 49 | `ig_links` (libvar, experiment) | measured link times: bots' own area-to-area times priced into the routing | -- | retired, removed in ig-0.5 | 28 maps: per-route pricing frags -0.35/min, -8 u/s; per-area speed factors level, no gain; momentum jumps not more often |
| 50 | `sv igstats` CTF lines (tool) | the CTF benchmark: flag events and per-window flag, base and carrier tallies | -- | tool | 14 maps baseline: 5.3 caps/10 min, 17% of pickups captured, carriers 250 u/s |
| 51 | brain libvars `ig_planwater`, `ig_plandrop`, `ig_planfall`, `ig_planfar` (with `ig_botplan`) | CTF movement on q2ctf1: the LMCTF grapple for bots, swimming in the simulator, hooks through water and up ladder shafts, grapple-downs at drops, fall damage priced, far-target hooks, a stuck hook let go; under-water hook fans and ladders priced for the hook (Billy's timed water carry: drill median 24.9 -> 22.8 s, best 18.9, Billy 18.6); turn hooks (q2ctf1 all bots 315 -> 324 u/s) | -- | trial (27914 only) | q2ctf1 9 x 10 min vs grapple-downs off: fall damage 1.47 -> 1.26 hp/min, hooks 8.0 -> 11.0/min, carriers 344 -> 326 u/s, pickups captured 27 -> 19% (all sig.); an earlier cut without the ceiling roll: fall damage 0.64, captures level |
| 52 | `ig_captimes` | CTF capture times in the capture message, and each map's fastest captures (ten players, the best bot), saved at once, shown with `captimes`, in the observer menu and at the level's end | ctf (trial) | trial (27914 only) | the table survives a restart (scratch server, 2026-11-29) |
| 53 | `ig_botarm` (brain libvar `ig_arm`) | B2: bots arm up before any task (a strong weapon with ammo, health + armour 80) and fight only when armed: unarmed bots retreat and never chase, weak guns hold fire beyond 160 units, the super shotgun closes in to 70 | ctf (trial) | trial (27913) | q2ctf1 6 x 10 min: armed 19.9 -> 9.8 s after a spawn, deaths before armed 30 -> 15%, weak-gun kills 16 -> 2%, pickups captured 21 -> 42%, carriers killed 15.5 -> 8.0/10 min (all sig.); the 14 maps the same way; railgun as a second gun: railgun kills 0 -> 14% on q2ctf1 |
| 54 | brain libvars `ig_shaftdrop`, `ig_shafthook` (with `ig_botnav`) | lift shafts: the drop down at its real price, a hook route back up when the plat is down, the ride when not; a plat's edge jumped onto | movement | trial (with ig_botnav, CTF on 27913) | q2ctf1: base-to-railgun route 38 -> ~7 s; stuck kills at the shafts 10 -> 2 / 12 matches; instagib 25 maps level |
| 55 | `ig_chasebrain` (testing) | a chased bot's brain status under the chase line: task > doing, route step, planner move, armed and weapon; sent by the brain as the bot's `ig_status` command | mod | testing switch, on on 27913 | -- |
| 56 | bot memory (framework) | each bot's memory: needs, the errand queue, this life's choices; item and enemy sections for later entries; `ig_memlog` logs it | brain | built, no behaviour change (12 seeded matches the same) | -- |
| 57 | brain libvars `ig_dash` (on, with `ig_botarm`), `ig_grabgo` + `ig_grabgate`, `ig_hold`, `ig_returns`, `ig_roles` | B3/B5 stances and CTF roles: the capture dash; get in and get out, gated; the standoff (roam, hold, overrun); returning our flag (dropped, hunt, search); roles by share with a roaming midfielder | brain | dash on 27913; the rest a package on 27914 for Billy | package vs today, 48 x 10 min: captures 3.9 -> 5.7 /10 min, frags +19% (sig.) |
| 58 | brain libvars `ig_rolejobs` (off), `ig_armreach` + `ig_armreachdefend`; diagnostics `ig_armerrlog`, `ig_deflog` | role jobs (midfielder escorts and cuts off, attackers return in a standoff); the arm-up's reach limit, defenders exempt in our base; tried and removed: the unarmed retreat, fighting with regular guns, the defender's leash | brain | reach limit and role jobs on 27914 | head to head, 96 x 10 min each: reach limit returns 4.1 vs 3.2 a match, carriers lost 3.6 vs 4.8; role jobs on top captures 4.1 vs 2.7 (sig.) |
| 59 | brain libvar `ig_plandropceilonly` (on) | the ceiling over a drop offered on a real drop only: bots grappled straight up in hallways for no reason | movement | built (brain 7dcf144) | q2ctf1, 4 x 10 min: straight-up hooks off water/ladder routes 363 -> 198, water hooks level; 24 x 10 min: speed level, carriers 334 -> 347 u/s (sig.) |
| 60 | brain libvars `ig_guard`, `ig_prefire` (off) | B4 defense: guard spots that see our stand and the ways in; pre-fire at our stand -- rockets timed to land as an enemy reaches it, the railgun held on it | brain | pre-fire on 27914; guard spots built, Billy to decide | head to head, 48 x 10 min: pre-fire 3.96 vs 3.04 captures (ns), guard spots even |
| 61 | brain libvar `ig_fcchase` (off); diagnostic `ig_chaselog` | chasing the enemy carrier: an armed bot runs after it at near its speed, aiming and firing, no item detours | brain | on 27914 | head to head, 96 x 10 min: returns 4.45 vs 3.68, enemy carriers lost 5.0 vs 4.2 (sig.), captures 3.8 vs 3.2 (ns) |
| 62 | brain libvar `ig_rolehuman` (off) | humans in the CTF roles: a human's role is read from where it plays; the bots fill the rest | brain | on 27914 | stand-in read right 60-80% of the time |
| 63 | brain libvars `ig_altroutes` (off), `ig_altroutefind`, `ig_routelog` | routes between the CTF bases: the ways across the middle (water included), Quake III's alternate routes for two-flag CTF; the run log | brain | on 27914 (carriers) | carriers pick their way: carriers lost 3.90 -> 3.19 (sig.), won 26 lost 18 |
| 64 | cvar `ig_hud` (off); commands `hudrole`, `hudspeed` | the CTF HUD's role line (under the team scores) and speed (low in the middle, over the weapon icon) | game | on 27914 | small text; per player toggles |
| 65 | brain libvar `ig_watersight` (off) | sight through water only where its surface is translucent (q2ctf1's pool is opaque) | brain | on 27914 | stock saw through all water |
| 66 | brain libvar `ig_taskfocus` (off); diagnostic `ig_nodelog` | returners keep to the task, fighting only our carrier | brain | on 27914 | carriers lost 4.29 -> 3.40 |
| 67 | brain libvar `ig_quad` (off) | CTF quad: runs from what bots saw (rough timing), alone or with a group; the holder leads a push | brain | on 27914 | q2ctf1 quad taken 0 -> ~3 per 10 min; h2h level |
| 68 | brain libvar `ig_doorround` (off) | blocked by an open rotating door: round its free end, not into the slab | brain | on 27914 | q2ctf1 door blocks 291 -> 142 |
| 69 | brain libvars `ig_stack`, `ig_runnerarmed` (off) | the runner has a power weapon; attackers take armour in their half first (25 s a life) | brain | on 27914 | runner armed 58 -> 100%, armour 26 -> 42; h2h level |
| 70 | brain libvar `ig_fclock` (off) | a defender that sees the enemy carrier locks on: only it, till it or the defender dies | brain | on 27914 | other enemies while locked 0%; h2h level |
| 71 | brain libvar `ig_armrailfirst` (off) | the railgun trip from the base once armed, before ammo top-ups and armour | brain | on 27914 | q2ctf1 railgun pickups 4.7 -> 11 / 10 min |
| 72 | brain libvars `ig_stilllog`, `ig_droppednow`, `ig_planwaterstall` (off) | the standstill watch, and the stalls it found: dropped flag, quad spot, the middle pool | brain | on 27914 | q2ctf1 6 matches: standstills 47 -> 19, 6 s+ 11 -> 3 (guards), pool 10 -> 0 |
| 73 | brain libvars `ig_planfcback`, `ig_fcdetour`, `ig_fctrace` (off) | a carrier takes no hook and no item detour that leads away from home | brain | on 27914 | q2ctf1 3 matches: carrier turn-backs 31 -> 10; 24 x 2 level (captures 6.0 -> 6.6, n.s.) |
| 74 | cvar `ig_hudteam` (off; with `ig_hud`); commands `hudteam`, `ig_myrole` (bots) | the team roles panel: every player on your team, top right, with role and what a bot does for the team | game | on 27914 | -- |
| 75 | brain libvars `ig_fclockmid`, `ig_fclockone` (off) | the locked-on defender chases to the middle, no further; one defender stays home | brain | on 27914 | farthest 0.52 of the way; unguarded 22.6 -> 19.6% (with 77) |
| 76 | brain libvar `ig_calls` (off) | carrier call-outs in team chat, Threewave's words (`FC near the blue Rocket Launcher`); mates note the carrier there | brain | on 27914 | landmark median 392 units off; results level with and without |
| 77 | brain libvars `ig_interceptors`, `ig_cutoffroute` (off) | two armed, best-placed bots head off the enemy carrier on its route home; never the runner, one attacker stays on the flag | brain | on 27914 | cut-off kills 2 -> 19; carrier passes the spot 78%, interceptor in front 53% |
| 85 | brain libvar `ig_raany` (off) | the red armour for any bot close by that knows it is up; a carrier only on its way home | brain (items) | on 27914 | red armour pickups 14.7 -> 18.2 / 10 min (sig.); captures, frags, deaths level / 12 matches |
| 84 | (brain libvar `ig_fcflee`, removed) | a carrier in a standoff near our base backs out of a fight it is losing | brain | tried, removed (no help) | own-base carrier deaths 10.9 -> 11.9-12.5%, captures level / 12 matches x 2 |
| 83 | brain libvar `ig_plandropland` (off) | Billy's quick way down a drop: off toward the landing spot, the hook at the floor there in the air, held to the floor | movement (planner) | on 27914 | red ledge drill 2.9 -> 2.0 s (Billy 2.0), no fall damage; 12 matches level |
| 82 | brain libvar `ig_fallprice` (off) | drops priced at Quake 2's fall damage, not Quake III's: q2ctf1's red rockets-and-cells ledge no longer a dead end | navigation (botlib, map load) | on 27914 | red ledge pickups 68 -> 150 (blue 175 -> 150); captures, fall damage level / 12 matches |
| 81 | brain libvars `ig_quadarmed`, `ig_quadtime` (off) | the quad only for armed bots (power weapon, super shotgun) or a group run; runs leave early to meet its return; no carrier detour home (`ig_quadfcreach 0`) | brain | on 27914 | not-armed quad pickups 20 -> 12 (all on runs), flag taken while the quad lasts 42 -> 52%; captures level / 12 matches |
| 80 | `ig_chasemodes` (off) | chase camera modes outside OSP: Classic, Smooth, Over-the-shoulder, In-eyes, Butt-cam (`chasemode`); mouse orbits, forward/back zoom | game (src/ig/ig_chase.c) | on 27914 | for spectators; no bench |
| 79 | brain libvars `ig_escortfirst`, `ig_escortahead`, `ig_escortjoin` (off) | B6 helpers: the escort goes before errands and meets our carrier ahead on its way home; a free armed bot joins it for 15 s | brain | on 27914 | mate in sight of our carrier 31 -> 32%; captures, returns, carriers killed level / 12 matches |
| 78 | brain libvars `ig_runnerquad`, `ig_quadany` (off) | the quad for anyone on offense: the holder may run, the runner may fetch it, a carrier takes it on the way home | brain | on 27914 | holders taking their flag 16 -> 22 / 12 matches; captures level |
| 48 | `ig_botplanclimb` | climbs as planner moves: fired on the run, let go by the sim | hook | folded: ig_botplan (ig-0.5, Billy approved it 2026-11-28) | 4 maps: standstill fires 71 -> 15%, speed at the fire 0 -> 285 u/s, climbs landing up top ~280 -> ~390; 28 maps level; LMCTF: hooks that climbed -2.7 pts, so OSP only |
| 47 | `ig_botfastjumps` | momentum jumps: gaps cleared only with speed, offered when fast, planned from 250 u/s; Billy's lip slingshot before them | movement | folded: ig_botnav (ig-0.5, Billy approved it 2026-11-28) | q2rdm11 walkway end jumped 46 -> 86%; ztn2dm3 ledge: column hits 91 -> 0%, lip slingshots 0.2 -> 0.88/try; 28 maps level; taken 0.02/bot-min in fights |
| 46 | `ig_botgapjumps` | routes jump gaps: bspc's gap jumps priced at their flight, missing ones added | movement | folded: ig_botnav | q2rdm11 pad-to-walkway drill 4/144 -> 165/165 finished; route from the pad landing 9.5 -> 3.3 s; 28 maps x 4: everything level |
| 44 | `ig_botroamgoal` | fair random roam goal: floor spots weighted by size, no water | movement | folded: ig_botnav | q2dm1/q2dm1pro 6 seeds: pool room time 7.4 -> 4.0% / 10.7 -> 7.9%, in water 5.1 -> 2.5% / 7.0 -> 4.5%; frags, speed, hooks unchanged |
| 43 | `ig_botpadreach` | routes through straight-up jump pads, taken with a hook from the top | hook | folded: ig_botnav | q2rdm11: 15 routes; drill: far floors 0/54 -> 54/66 with the pad top; 28 maps level, q2rdm11 +10 u/s, upper +4.8 pts |
| 42 | `ig_botpadbounce` | steer off a pad that bounces a bot straight up (bot frozen forever) | movement | folded: ig_botplan | q2rdm11 6 bots x 8 matches: bots frozen 2+ s 4 -> 0; other stats unchanged |
| 41 | `ig_chasespeed` | chase-camera speedometer under the chase line | mod | approved (ig-0.5) | -- |
| 40 | (planner, branch `planner`) | one movement planner: simulate options, pick among the best | movement | layer `ig_botplan` (ig-0.5) | v1 works: 28 maps 309 -> 330 u/s, upper 27.7 -> 31.1%, frags +5%; q2rdm11 lava trips halved |

The tricks these features carry, and how the movement planner must keep each one: `BOT-TRICKS.md`.

Config-only change, not an IG switch: `allow_railgun 0` in instagib.cfg (no railgun/slug pickups, ready).

## IG-1: `ig_noblaster` -- no blaster in the OSP loadout

- **Requirement:** with `ig_noblaster 1`, players and bots under the OSP rulesets spawn without
  the blaster. Default `0` is upstream (blaster always given). Read where the loadout is built
  (`OSP_initWeapItem`), so it takes effect at game start or a config reload, like `weapon_have`.
- **Why:** OSP's `weapon_have` has no bit for the blaster (`start_weap[0]` is hardcoded 1), so a
  railgun-only instagib config still spawns a second weapon. Instagib is railgun only.
- **Where:** `src/ig/ig_main.c` (`IG_StartBlaster`), one `// IG:` call in
  `src/tourney/osp_main.c`. Only safe alongside infinite slugs (`dmflags` 8192), since
  `NoAmmoWeaponChange` falls back to the blaster.
- **Tested:** `instagib.cfg` with `ig_noblaster 1` on q2dm1: a player spawns with the railgun only
  (`use blaster` is refused, weapon cycling stays on the railgun); with `ig_noblaster 0` the blaster
  is back. Q3 bots keep firing the railgun.

## IG-2: leaving instagib restores the stock rules

- **Requirement:** after `instagib.cfg`, a Config vote (or `exec`) to any shipped mode config puts back
  everything instagib changed that upstream's mode configs do not set: `dmflags`, `weapon_have`,
  `weapon_initial`, `start_slugs`, `max_slugs`, `damage_railgun`, `motd_file`, all 26 `allow_*`,
  `ig_noblaster` and `ig_bothook`.
- **Why:** cvars persist across configs; without this a vote from instagib to `dm` stays railgun-only.
- **Where:** the "instagib fork" block at the end of `colosseum/server.cfg`, which every mode config
  execs first. Values are the library defaults (engine default 16 for `dmflags`).
  `tools/cfgcvars.py` lists `nochat` and the `allow_*` table names as registered indirectly.
- **Tested:** `+exec instagib.cfg +map q2dm1`, then `exec configs/dm.cfg`: all of the above read back at
  their defaults (2026-11-20). `make check`: cfgcvars clean.

## IG-3: no bot chat in any mode

- **Requirement:** bots never chat, whatever the mode (`nochat 1`). Upstream leaves `nochat` unset,
  which is chat on; this is the server's choice, not a default.
- **Why:** Billy wants quiet bots on every mode, including future ones.
- **Where:** `colosseum/server.cfg`, which every shipped mode config execs first, so a new mode
  config that follows the same pattern gets it too. Pushed to the bot library at load
  (`BotInitLibrary`), which happens every map, so it applies from the next map.
  Q3 bots read it as `bot_nochat` (be_interface_q2.c remap, ai_chat.c).
- **Tested:** `exec configs/dm.cfg` reads back `nochat 1`.

## IG-4: `sv igstats` -- movement and engagement counters

- **Requirement:** a measurement window, like upstream's `sv botstats`, that reports per client:
  frames alive, frames on upper levels, distance travelled, jump pad launches, hook shots, frames
  on the hook, lives, time from spawn to first contact, and rail shots. `reset` opens it, `off`
  closes it. It counts and never acts, so it needs no switch.
- **Why:** the planned bot work (hook routes, slingshots, purposeful roaming) is judged by these
  numbers, which `sv botstats` does not have.
- **Definitions:** "upper" = feet more than 96 units above the mean height of the map's
  `info_player_deathmatch` points. "First contact" = the first rail shot, damage taken or death
  after a spawn inside the window (lives already running when it opens are not timed). A pad
  launch is debounced over 5 frames. A hook shot is the client's hook entity appearing. Rail shots
  come from OSP's accuracy table, so they read 0 outside the four OSP rulesets.
- **Where:** `src/ig/ig_stats.c`; `// IG:` calls in `g_svcmds.c` (command), `g_main.c` (end of
  `G_RunFrame`), `g_trigger.c` (`trigger_push_touch`).
- **Tested:** igbench smoke runs on q2dm1 and q2rdm11: every bot reported, pads counted on
  q2rdm11 and none on q2dm1, contacts close to lives. The same seed replays identically.

## IG-5: `tools/igbench.py` -- seeded bot matches under a server config

- **Requirement:** play N seeded, frame-counted matches of one botlib's bots under a server config
  (default `instagib.cfg`) on installed maps, read `sv botstats` and `sv igstats`, and report
  per map with 95% bootstrap intervals; compare a run against a base run (feature on vs off via
  `--set`). Optional server-side demos (`--demo`).
- **Why:** project rule: every AI change ships with a feature on vs off report. botduel.py compares
  two botlibs on stock maps and cannot run a server config or custom maps.
- **Where:** `tools/igbench.py`, reusing botduel.py's seed shim, waits and parsers. It builds a
  throwaway tree linking the install ($Q2) with the library under test (LIB) and copies the map's
  Q3 .aas; nothing is written into the install.
- **Tested:** the same seed replays a match identically (igstats, botstats and kill lines) and
  another seed differs; demo recording on vs off gives an identical match; skill 1 vs skill 5
  shows a difference (sensitivity control, see the baseline commit).

## IG-6: `ig_bothook` -- the Quake III bots use the offhand hook

- **Requirement:** with `ig_bothook 1` (default 0) and the OSP hook on, Quake III bots take grapple
  routes in the AAS file: walk to the route's start, aim at the anchor, `hook`, ride the pull, and
  `unhook` on arrival or when the pull stops gaining ground. `ig_bothook_cost` (default 150 =
  1.5 s) is a grapple route's fixed cost. Off, the brain gets its own defaults: upstream.
- **Why:** stock Q3 bots never hook (0 hooks/min in `ig-0.1-baseline`): grapple routes need
  `bspc -grapplereach`, the AI's `bot_grapple`, an offhand command, and a hook entity the brain
  can see -- none of which existed for Q2. First step of the bots' hook work.
- **Where:** game: `src/ig/ig_bot.c`, one `// IG:` call at the start of `BotRulesetLibVars`
  (`bl_main.c`). Brain (backport fork): `botlib/be_ig_hook.c` -- hook entities classified in
  `Q2BotUpdateEntity`, the bot's OWN hook judged by its position on the bot-to-anchor line in
  `GrappleState` (stock Q3 counts any visible hook), grapple costs rewritten after the AAS file
  loads. Contract: `docs/botlib-contract.md`, "Instagib fork". AAS files: `bspc -grapplereach`
  (server repo, `tools/build-aas.sh`).
- **Tested:** igbench, feature off vs `ig-0.1-baseline` and feature on vs off, on q2dm1, q2rdm11,
  ztn2dm3 (report in the server repo, bench/ig-0.2-hook-climb).

## IG-7: `ig_botroam` -- hunt goals instead of the random one (removed 2026-11-28)

- **Removed (2026-11-28):** Billy judged it not fully developed; removed with IG-8. The game switch, the brain's
  ai_ig_roam.c (peace mode and the move debug line moved to ai_ig_plan.c) and the high-ground points in
  botlib/be_ig_hook.c went with it at first. IG-44's fair roam goals (ig_botnav) are a separate thing and stay.
- **High ground kept, in ig_botnav (2026-11-28, Billy's call):** without it, time on upper levels fell 29.0 ->
  23.1% (28 maps x 4, significant). Now game_q3/ai_ig_highground.c (libvar `ig_highground`, pushed with
  `ig_botnav`): an idle bot's random goal becomes one of the map's 16 high points, at `ig_highgroundchance`.
  28 maps x 4 against the old roaming (hunting + high ground): chance 1.0 upper 33.9%, frags 4.34 (-0.26, sig.);
  0.7: 29.8%, 4.38 (-0.22, sig.); 0.5 (default): 27.8%, 4.44 (-0.16, n.s.); none: 23.1%, 4.57. The hunting had
  brought bots together; high ground spreads them out.

- **Requirement:** a Quake III bot with nothing to pick up goes where it last saw (120-degree view,
  3000 units) or heard (firing, 1500 units) an enemy, the freshest trace up to 10 s old, instead of
  `AAS_RandomGoalArea`'s random area. It passes through (picks its next goal within 160 units) and
  re-plans on a trace 3 s fresher. Item goals are never replaced, so deathmatch's item gathering is
  unchanged. `ig_botdebug` (1 quiet, 2 everything) has bots say their choice in chat. Default off.
- **Why:** in instagib every item is removed, so all a stock bot ever does between fights is walk to a
  random area anywhere on the map.
- **Where:** brain `game_q3/ai_ig_roam.c`; `// IG:` calls in `ai_dmnet.c` (BotGetItemLongTermGoal) and
  `ai_dmq3.c` (BotDeathmatchAI). Game: `ig_botroam` -> libvar `ig_roam`.
- **Tested:** igbench, roam on vs off (hook on): frags/min 4.54 -> 5.40 (significant), time to contact
  4.38 -> 3.96 s, accuracy unchanged.

## IG-8: `ig_botrevenge` -- a grudge (removed 2026-11-28)

- **Removed (2026-11-28)** at Billy's call, with IG-7: ai_ig_revenge.c, its `// IG:` calls in ai_dmq3.c, the
  game cvars `ig_botrevenge`, `ig_botrevenge_window`, `ig_botrevenge_time` and the chat debug `ig_botdebug`.

- **Requirement:** a bot killed twice in a row by the same player within `ig_botrevenge_window` (60 s)
  hunts that player (IG-7's hunt, even with roam off) and prefers them as its enemy when in view, for
  `ig_botrevenge_time` (20 s) or until it kills them. It knows only what it perceived. Default off.
- **Why:** Billy's request: bots that react to being farmed.
- **Where:** brain `game_q3/ai_ig_revenge.c`; `// IG:` calls in `ai_dmq3.c` (BotFindEnemy, the
  obituary). igbench counts grudges and settlements from the brain's `ig: revenge` lines.
- **Tested:** fires ~1.1 per bot per minute in instagib, 40% settled -- too often; the trigger is being
  rethought (humans only / 3 in a row / cooldown). Keep off until decided.

## IG-9: `ig_botsling` -- slingshot: jump, hook ahead, let go

- **Requirement:** with `ig_bothook`, a bot running a long clear stretch of route (700 units ahead,
  at least 450 horizontally, running that way at 200+) jumps, hooks a solid non-sky anchor ahead at
  10-26 degrees up (350-1100 units, 40-450 above the eye, body path and landing floor checked), and
  lets go once pulled half the remaining distance or past a quarter of it at 850+ -- the pull measured
  from where the hook latches -- or after 0.8 s, or when stalled; 3 s cooldown. Default off.
- **Why:** stock Q3 bots only hook standing at a grapple route's start; human players slingshot.
  Billy's brief: include a jump to really boost.
- **Where:** brain `game_q3/ai_ig_sling.c` (one `// IG:` call at the end of AINode_Seek_LTG's
  movement) and `botlib/be_ig_hook.c` (`IG_HookNear`). Game: `ig_botsling` -> libvar `ig_sling`.
- **Tested:** igbench vs roam only: 2.4 slingshots per bot per minute, speed 261 -> 269 u/s
  (significant), frags/accuracy/falls unchanged. Of attempts, 39% are full slingshots (released at
  975 u/s), 57% never latch (hook misses or is refused) -- the next refinement.

## IG-10: `ig_botfighthook` -- a hook mid-fight

- **Requirement:** with `ig_bothook`, a bot fighting a visible enemy 250-1800 units away hooks, mostly
  right after it fires (the railgun's reload): a short anchor (180-450) diagonally sideways and up,
  within 55 degrees of its view (it turns no faster than its character); jumps if grounded; rides about
  0.25 s and lets go; 2.5 s between. Default off.
- **Why:** Billy hooks mid-fight for a better angle and to be harder to hit.
- **Where:** brain `game_q3/ai_ig_sling.c` (`IG_CombatHook`), one `// IG:` call after BotCheckAttack in
  AINode_Battle_Fight. Game: `ig_botfighthook` -> libvar `ig_fighthook`.
- **Tested:** igbench, on vs off (roam, slingshot on): 1.6 fight hooks per bot per minute, 53% latch;
  rail accuracy +2.0 points (borderline), frags/deaths unchanged -- symmetric between bots by design;
  harder-to-hit is judged against a person.

### IG-10 addendum: reposition (2026-11-21)

- **Requirement:** after a kill (40% of the time) or after two misses in a row (a shot with no kill
  within 0.4 s -- exact in instagib), the bot hooks away at once, ignoring the combat hook's cooldown,
  up to 90 degrees off its view; also from the route nodes, since a kill ends the fight node.
- **Why:** Billy: after a kill he sometimes hooks away to reposition; after two misses he repositions quickly with the hook and tries again.
- **Tested:** igbench vs the combat hook alone: 3.4 repositions per bot per minute; rail accuracy
  37.9% -> 47.1% (fewer shots from a spot that just missed twice), hooks 6.9 -> 10.4/min, speed +5.7;
  frags/deaths unchanged.

### IG-9 addendum: staying out of lava (2026-11-21)

- Anchors are traced with lava and slime and refused through them; the slingshot and combat-hook jumps
  check 500/400 units of safe floor first; the flight path is checked to the anchor and beyond. A bot
  in lava or slime hooks nearly straight up (85-65 degrees, 55-45 as a fallback; the sky when
  `hook_sky` allows, pushed as `ig_hooksky`), preferring an anchor with safe floor under it, and
  re-hooks toward safe floor if it hangs over the pool. Hooks fire only after two aimed thinks.
- **Tested:** q2rdm11, 10 matches: lava deaths 157 -> ~80; of escapes started, 66 of 67 ended over
  safe floor.

## IG-11: strafe jumping (experimental, off)

- **Requirement:** `ig_strafe` (brain libvar; game cvar `ig_botstrafe` since IG-31) 1: on a long straight route stretch at
  running speed the bot jumps and, in the air, wishes at the angle whose cosine is
  (300 - 30) / speed to its velocity, toward the route's side, and jumps again on landing.
- **Why:** Billy: the bots should be faster; Quake II's air acceleration (PM_Accelerate with 1) adds
  speed this way.
- **Tested:** no gain. Corridor maps (q2dm1, q2rdm11, ztn2dm3) and open ones (aerowalk, campgrounds,
  q2rdm12): average speed unchanged, landing speed no higher than take-off, and it costs some
  slingshots. Left in, off, for a later look (a bot thinks at 10 Hz; routes bend too soon).

## IG-12: speed counters in `sv igstats`

- `fast` / `faster`: frames moving faster than 400 / 600 units/s (running is 300). The whole-match
  average speed is mostly fighting; these show the bursts hooks give. Stock Q3 bots vs the fork's
  instagib.cfg (2026-11-21): over 400 u/s 2.2% -> 13.2% of the time, over 600 0.6% -> 7.5%.

### IG-9 addendum (2026-11-21, evening): the slingshot, nailed

Billy's move: jump, hook the floor (or a far wall) ahead, let go quickly, about two hops, then
sling again or stop. What was wrong, found by logging the hook game-side against the brain:
- `AngleDifference` was undeclared in ai_ig_sling.c: every aim check read garbage.
- The body-clear check traced along the hook line, which for a floor anchor runs into the floor.
- Q3's view turn eases and carries angular speed between frames; the game fires a hook command
  along the LAST usercmd's view. Now every hook (slingshot, combat, lava) flicks onto its anchor
  and fires on the very next think, only if no other view was sent in between (`IG_FlickReady`).
- A shallow floor hook catches up to 300 units off the aimed spot: the latch is also read from the
  pull itself (speed > 800 toward the anchor).
Results (30 matches, q2dm1/q2rdm11/ztn2dm3): hooks caught within 100 units of the aim 28% -> 82%,
never caught 14% -> 2%; slingshots 3.5 -> 9.1/bot/min; hooks 15.5/min; > 400 u/s 14% of the time.
Also: igstats `railhits` (OSP's rail-only table). botstats' hits counted hook damage, so the
"rail accuracy 47%" of ig-0.3 was hooks hitting players; real rail accuracy is ~35% before and after.

### IG-9 addendum 2 (2026-11-21): longer chains

A chain no longer ends where the route bends: from 200 u/s it goes on toward the route's nearer
part (`IG_RouteNear`), and the anchor search, after the way the bot moves, also looks toward the
route ahead (round the corner). 30 matches: chains of 3+ hooks 10% -> 16% of slingshots, single
slingshots 54% -> 46%; hooks 15.5 -> 17.1/min (Billy 18); slingshots 9.1 -> 10.6/bot/min.

## IG-13: `ig_botpadhook` -- hook to a jump pad's landing (experimental, off)

- **Requirement:** `ig_botpadhook 1` (libvar `ig_padhook`): flying a jump pad (the brain notes the
  pad reachability's landing spot each frame, `IG_NotePadFlight` in BotFinishTravel_JumpPad), the
  bot hooks through a point above the landing (the whole body's path must clear the ledge lip) and
  lets go within 110 units of it.
- **Why:** Billy: on a jump pad the bot hooks to reach the landing faster.
- **Tested:** `igstats padflight` lines (game-side, pad touch to landing, hooked or not). On
  q2rdm11/campgrounds/tltf2 (8 seeds each) it is not faster: flights of 500-800 units 1.44 s off,
  1.58 s on (73% hooked). These pads launch at 650-950 u/s; OSP's 975 u/s pull replaces that
  velocity rather than adding to it. Off until a variant beats the arc.
- **Billy's trick, both halves** (2026-11-21, after he named q2rdm11's big room): (1) into the pad:
  when the route takes a jump pad 200-700 units ahead (AAS_PredictRoute stopping at TFL_JUMPPAD),
  jump, flick onto the pad's floor, pull, and let go 90 units short so the momentum carries the bot
  onto the trigger; (2) mid-air: a short pull toward the landing (0.4 s from the fire), then let go.
  q2rdm11 + campgrounds, 10 seeds: 268 into-pad hooks, 81% let go near the pad, 83% of those launched
  by it. Averages unchanged (pads/min, speed): pad use follows goals, and the saved run-up (~0.5 s
  per pad, 975 u/s pull against 300 u/s running) is too small a slice of a match to show. Still
  off by default; on for Billy to judge on the 27913 test server.
- **End of the arc** (Billy: the hook just before the landing, near the end of the arc, for a small speed gain): the mid-air hook waits until the bot is near the top or coming down (vertical speed
  under 100) within 450 units of the landing, and then, from above, hooks the floor just past the
  landing (a pull down and forward), 0.35 s. Matched pads (same distance and rise), off vs on: the
  big room's flights 1.40 vs 1.41 s (145/168 flights); other groups within noise. No cost in
  suicides or speed.

### IG-9 addendum 3 (2026-11-21): real slingshot distances

Billy, watching: the hooks landed too close to the bot to work as a slingshot. 38% of anchors were
under 200 units (the 24-30 degree pitches added with the wider search). Now 6-18 degrees down, 12
first, and at least 250 units: anchors mean 329 (Billy 275), average speed +5.7 u/s, hooks
17.1 -> 15.2/min, slingshots 10.6 -> 9.2/bot/min (30 matches).

### IG-13 addendum (2026-11-21): a pad flight is the pad hook's alone

Billy (q2rdm11 big room): bots hooked never hook below or short of the landing in mid-air. Those were
slingshot chains and combat hooks carrying on in the pad's arc (floor anchors along the current
motion). While a pad flies the bot (`IG_InPadFlight`), a chain ends, strafing stops, and combat /
reposition hooks wait for the landing; only the pad hook may fire. Also measured: on the twin pads
of q2rdm11 the real landing is on average 60-90 units short and 64-80 lower than the planned
(reach end) spot, sometimes the level below -- the end-of-arc hook is aimed at the planned spot.

## IG-14: `ig_botstrafehack` -- bots land like Q2PRO clients (off)

- **Requirement:** `ig_botstrafehack 1` clears PMF_TIME_LAND before a bot's pmove (`IG_BotPmove`,
  p_client.c ClientThink), which is what Q2PRO's `sv_strafejump_hack` does for Q2PRO/R1Q2 clients.
- **Why:** a bot's pmove runs with the server's default parameters (svs.pmp), lock on, while Billy
  on Q2PRO never has the 144-200 ms post-landing jump lock.
- **Tested** (30 matches, q2dm1/q2rdm11/ztn2dm3): no measurable change, alone or with IG-11 strafe
  jumping (speed 301 vs 300-302, >400 u/s 15.0 vs 14.7-15.5%). Bots' landing hops already average
  ~620 u/s: the lock is not where their speed goes. Kept, off, for parity.

## IG-15: `ig_moverec` -- record a person's movement (off)

- **Requirement:** `ig_moverec 1` logs every movement command of a person (never a bot) as an
  `igmove` line (`IG_MoveRecord`, after the pmove in ClientThink): horizontal and vertical speed,
  ground, hook state, forward/side/up keys, view angles, position.
- **Why:** Billy keeps his slingshot momentum by strafe jumping during it; the bots' strafe code
  (IG-11) guesses the timing. His recorded keys and view turns are the reference to copy.
- **Tested:** in his recording session on 27913 (lines present, one per usercmd).

## IG-17: `ig_botpullhop` -- hop off the floor while a slingshot pulls (off)

- **Requirement:** `ig_botpullhop 1` (libvar `ig_pullhop`): while a slingshot's hook pulls, a bot
  touching the floor jumps that frame, where the floor ahead along its motion is safe.
- **Why:** from Billy's recording (IG-15), slingshot for slingshot: same anchors (315 vs 313 units,
  14 deg down), same 0.2 s pull -- but the bots were on the floor 41% of the pull (Billy 20%) and
  let go at 462 u/s (Billy 754). A floor anchor drags the body into the floor, where ground friction
  takes ~60% of OSP's 975 u/s each frame; a jump clears the ground before the friction.
- **Tested** (30 matches): speed 301 -> 313 u/s, > 600 u/s 8.2 -> 10.8% of the time, let-go speed
  462 -> 830. Cost: q2rdm11 falls/lava 0.24 -> 0.35/min (0.41 without the safe-floor check).
  Tried and dropped: pushing toward the hook while pulled (no gain), delaying the let-go for a hop
  (lost the gain: a held jump key cannot jump again).

## IG-18: `ig_scoremap` -- the map's name on the scoreboard (off)

- **Requirement:** `ig_scoremap 1`: the OSP scoreboard (OSP_showScores) shows `level.mapname` (the
  file name, no `.bsp`) centred above the leader banner (`IG_ScoreMapLine`, src/ig/ig_menu.c).
- **Why:** Billy wants the board to say which map it is.
- **Tested:** in game on 27913.

## IG-19: `ig_votemaplist` -- pick the map from a list (off)

- **Requirement:** `ig_votemaplist 1`: the vote menu's Map row opens a list of the rotation's maps,
  12 a page with next/previous, the staged one starred; picking one stages it as the stepping row did
  (resp.osp_r290 / osp_r254 bit 1) and returns to the vote menu on the Map row.
- **Why:** Billy: show all the options instead of cycling through each one (28 instagib maps).
- **Tested:** in game on 27913.

## IG-20: `ig_botstairhook` -- Billy's stairwell trick (off)

- **Requirement:** `ig_botstairhook 1` (libvar `ig_stairhook`), with the slingshot on: when the route
  500 units ahead rises 48-320 units (stairs, a ramp), the slingshot's jump is followed by an upward
  hook: 12-36 degrees up, straight on or up to 35 degrees to a side (the stairwell's walls), 200-650
  units out, hitting above the top of the climb, the body's path along the pull clear of the steps.
  It lets go at the top's height (or after 0.5 s, or stalled).
- **Why:** Billy: hook a side wall going up stairs to slingshot up the stairwell.
- **Tested** (24 matches, q2dm1/q2rdm11/ztn2dm3, with IG-17 on): 940 stair hooks (q2dm1 547),
  72% let go at the top, 12% never latched. Averages unchanged (speed +1.4 u/s, upper +1.5 points,
  both within noise; falls/lava unchanged): stairs are a small slice of a match.
- **Not every time** (Billy): a climb is hooked with chance `ig_stairchance` (libvar, default
  0.35); declined, the bot runs up and does not ask again for 2.5 s. Stair hooks q2dm1 547 -> 209,
  q2rdm11 311 -> 111; other averages unchanged.

## IG-21: `ig_botaffinity` -- hook affinity per character (off)

- **Requirement:** `ig_botaffinity 1` (libvar `ig_affinity`): each Q3 bot has a hook affinity 0-1,
  character trait 49 (`CHARACTERISTIC_IG_HOOK`, chars.h); default_c.c sets 9 = "not set", worked out
  as 0.10 + 0.85 x (0.6 x JUMPER + 0.4 x AGGRESSION) (stock bots: Phobos 0.20 ... Klesk 0.95).
  scale = affinity / 0.55 (0.55 = the former behaviour) multiplies: slingshot start chance (and its
  cooldown), chain chance, stair chance, reposition and combat-hook chances, both pad tricks. Climb
  routes and the lava escape are never scaled.
- **Why:** Billy: a per-bot hook preference, some bots hooking a lot and some little.
- **Tested** (24 matches, with IG-17/IG-20): averages unchanged; per bot, hooks/min spread 12.0-17.0
  (off, random) -> 8.7-17.5 (on), the runners at the bottom (Phobos 8.7, Slash 10.4, Crash 11.1);
  the masters gain less (Klesk 13.9 -> 15.7): at 0.55 nearly every slingshot chance is already taken.
  Note: the character parser takes no negative numbers (a -1 broke default_c.c).

### IG-21 addendum (2026-11-22): fewer runners

Billy: fewer runners, more above average. The derived affinity is now 0.30 + 0.65 x (0.6 x JUMPER +
0.4 x AGGRESSION): stock bots 4 runners (< 0.45: Phobos 0.38, Ranger 0.40, Crash 0.42, Wrack 0.45),
6 average, 16 above average, 9 masters (was 8 / 10 / 10 / 7). Calibration unchanged (0.55 = former
behaviour), so the roster as a whole hooks somewhat more.

### Hang fixes (2026-11-22, Billy saw Razor stuck on q2rdm11)

- A combat/reposition hook still out when the fight ended was left to travelling, which only waited
  for it (a fight hook still under way); only the fight step lets go, so the bot hung until OSP's
  hook_holdtime (7.5 s). Travelling now runs that step.
- A route (climb) hook past its 1.5 s hold that gets no closer (8 units) to the landing for 0.6 s
  lets go (`IG_GrappleDist`): Q3's own give-up waits for the hook to go out of sight.
- 24 matches (q2rdm11/q2dm1/ztn2dm3): bot hooks hung 1 s+ 28 -> 9, 3 s+ 7 -> 0, 6 s+ 3 -> 0;
  hooks/min 14.4 -> 15.8, speed +6 u/s (n.s.).

## IG-22: `ig_endvote` -- the end-of-match map vote (off)

- **Requirement:** `ig_endvote 1` (OSP rulesets): 3 s into the intermission every person (not bots)
  gets a menu of `ig_endvotemaps` (default 4, 2-8) maps from the mode's map list (`map_file`): the
  rotation's pick first, then random maps other than the one just played, unplayed ones first. Live
  counts and a countdown; a vote can be changed. It closes after `ig_endvotetime` s (default 15, 5-60)
  or once everybody has voted; most votes wins (a tie drawn at random, no votes = the rotation's pick),
  the level changes 3 s later. `mapvote` reopens the menu, `mapvote <n>` votes. Not held after a passed
  map or config vote or `map` (`manual_map`), on dmflags same-level, or with only bots on.
  Code: src/ig/ig_endvote.c; hooks in G_RunFrame (holds the exit while open), ClientCommand (menu keys
  ahead of the intermission guard) and p_view.c (the hi-score page refresh does not draw over the menu).
- **Why:** Billy: end-of-match map vote (Phase 2 roadmap).
- **Tested:** on 27913 with Billy (2 min timelimit). Bots-only match: no vote, rotation unchanged.
  Two bugs found there: OSP closes every menu 2 s into the intermission (ClientThink), so the menu now
  opens at 3 s; the intermission skips the menu flush, so the vote menu redraws on each key press.

## IG-23: `ig_menufast` -- menus redraw on the key press (off)

- **Requirement:** `ig_menufast 1`: osp_PMenu_Update sends the menu at once (reliable) instead of
  marking it dirty for ClientEndServerFrame's flush 0.2 s after the last press.
- **Why:** Billy: the menus feel laggy. The donor (OSP) sent every press at once; the delay is
  upstream Colosseum's bandwidth saving (~1.3 KB a redraw), not a 1998 limit.
- **Tested:** in game on 27913 (approved it).

## IG-24: `ig_nofallfx` -- no landing dip or grunt without fall damage (off)

- **Requirement:** `ig_nofallfx 1`, outside campaigns, with dmflags DF_NO_FALLING (8): a landing hard
  enough for fall damage (delta >= 15) makes the short landing thud (EV_FALLSHORT) instead of the grunt
  (EV_FALL / EV_FALLFAR), and sets no `fall_value`, so the view does not dip. Softer landings are
  unchanged (footstep). With fall damage on it changes nothing. Hook: P_FallingDamage (p_view.c).
- **Why:** Billy: instagib already has no fall damage, but the grunt and the dip still feel like it.
- **Tested:** in game on 27913.

## IG-25: `ig_railsplash` -- rail jumping (off)

- **Requirement:** `ig_railsplash 1` (or `2`), outside campaigns: where a rail slug stops on a solid,
  non-sky surface, every client (`1`: only the shooter) within `ig_railsplash_radius` (120) with a
  clear line from the impact is pushed away from it by `ig_railsplash_kick` x (1 - dist/radius) u/s
  (900 next to it), no damage. Hook: the end of fire_rail (src/ig/ig_rail.c).
- **Why:** Billy: rail jumping in instagib; a setting, shooter only by default.
- **Tested:** on 27913 by Billy: 450 too weak, 700 better, 900 approved it.
- **Next:** bot rail jumps (bspc rail-jump routes with this push, the railgun on the weapon-jump travel,
  scaled by hook affinity).

## IG-26: `ig_botroutes` -- bots replay recorded routes (off, experimental)

- **Requirement:** `ig_botroutes 1` (OSP, hook on): routes in `q3bot/maps/<map>.route` (next to the
  navigation file; made by server/tools/route-extract.py from an `ig_moverec` log, chat-marked
  start/stop/bad or `--auto`). A bot near the first quarter of a route, on the ground, with no enemy
  in sight, takes it with chance `ig_routechance` (0.5, checked once a second); it follows the
  recording's keys and view at the nearest point ahead, jumps where the recording took off, fires each
  hook at the recorded anchor and lets go where the recording did; the brain's hook commands are
  dropped meanwhile. It leaves at the end, 128 units off the path on the ground (256 in the air or
  hooked), on a missed hook, an enemy in sight on the ground, or twice the recorded time.
  `ig_routedebug 1`/`2` logs it. Code: src/ig/ig_route.c, hooks in BotExecuteInput and
  BotClientCommand.
  A route plays only on the hook style it was recorded with (`hook <type>` line in its block, OSP when
  absent), and a hook that has latched while the bot moves under 60 u/s for 0.3 s is let go of and
  the route left ("stalled").
- **Why:** Billy: teach the bots his fast grapple route on q2rdm11.
- **Tested (2026-11-22, q2rdm11, 5 recorded runs):** bots take it and fire the hooks at the right
  points, but 0 of 12 attempts reached the end (best ~half): a frame-by-frame copy diverges after a
  different entry speed. **Next:** rework around hook events (jump, hook the anchor, let go near the
  recorded release point, steer to the next hook with the bot's own movement).
- **Fixed (2026-11-23):** on LMCTF's hook (half OSP's speed) Mynx replayed Billy's OSP gap crossing on
  q2rdm11: the hook latched ~0.3 s late, 90 units down in the gap, and the pull pinned her to the far
  wall under the lip for the hook's 7.5 s hold. Now LMCTF skips OSP recordings, and the stall rule
  lets go on any hook.

## IG-27: `ig_botpeace` -- bots that only move (off)

- **Requirement:** `ig_botpeace 1` (libvar `ig_peace`): BotFindEnemy returns no enemy and the roam
  code keeps no traces to hunt, so Q3 bots never aim, shoot or chase; everything else (routes, hooks,
  roam goals) runs.
- **Why:** Billy: watch the bots grapple without fighting; also takes enemy interruptions out of
  route tests.
- **Tested:** 27913, q2rdm11, 5 bots, 1 min: 0 kills, 74 slingshots.

## IG-28: `ig_botaffinitychance` -- affinity is the slingshot chance (off)

- **Requirement:** with `ig_botaffinity 1` and `ig_botaffinitychance 1` (libvar `ig_affinitychance`):
  a slingshot chance is taken with probability = the bot's hook affinity, instead of
  clamp(1 + (affinity/0.55 - 1) x 0.77, 0.4, 1).
- **Why:** Billy (no-fighting test): asked whether every bot was a heavy hooker Every derived affinity is
  >= 0.5 since the IG-21 floor, so the old formula took ~every chance for every bot (5 bots: 368-394
  slingshots in the same time).
- **Tested** (igbench, 60 matches: q2dm1/q2rdm11/ztn2dm3 x 20 seeds, 5 min): slingshots/bot/min
  9.9 -> 8.8 (q2dm1), 9.9 -> 8.4 (q2rdm11); frags, deaths, rail accuracy unchanged. Per bot
  (34 characters) hooks/min 9.6-16.4 (sd 1.43) -> 9.2-15.4 (sd 1.67): runners drop (Ranger 11.1 -> 9.5,
  Slash 12.6 -> 10.4), masters stay (Xaero 15.5, Sarge 14.1 -> 15.2). A modest spread: climbs and
  fight hooks are not scaled by it.

## IG-29: `ig_botwalkway` -- slingshots stay on the walkway near lava (off)

- **Requirement:** `ig_botwalkway 1` (libvar `ig_walkway`): where lava or slime lies within 192 units
  to either side of a slingshot's line (out to its length + 300), the floor along the line may not
  fall more than 48 below the lower of the bot's feet and its aim point; checked for the slingshot's
  start, a chain's next jump, and each candidate anchor's flight line. Away from lava nothing changes.
- **Why:** Billy (q2rdm11 lava room): bots hook at angles that throw them off the walkways.
- **Tested** (igbench as IG-28): applied everywhere, the rule cut q2rdm11 lava landings 135 -> 86 but
  cost q2dm1 a third of its slingshots and 24 u/s. Near lava only, side 192: q2rdm11 lava landings
  135 -> 103, lava deaths 0.39 -> 0.23/min, speed -2.8 u/s (not significant), slingshots 9.9 -> 9.1/min;
  q2dm1 and ztn2dm3 identical to the baseline. Lava landings after combat hooks and high-ground walks
  (half of them) are not covered.

## IG-30: `ig_botunstuck` -- stuck bots go back to a spawn point (off)

- **Requirement:** `ig_botunstuck 1`: a bot whose box is inside something solid (MASK_PLAYERSOLID) for
  a second, or that stays within 16 units across the floor for `ig_botunstuck_time` seconds (10)
  while asking to walk and not on the hook, is moved to a spawn point the ruleset picks, like a
  teleporter (flash, hook let go, no frag change). Never onto another player: it waits a think if
  the spot is taken. Logs `ig: unstuck <slot> solid|still at x y z`. Bots only; any mode.
- **Why:** Billy saw four bots ride q2dm1pro's lift up and down for minutes, bots looking straight up.
  The lift (func_plat, x 1664-1792, y 960-1088) rises into a player-clip lid that starts at its top
  height (z 1024) and covers all of it but a strip at the south edge. Bots stand in the middle, are
  carried into the clip, and pmove can no longer move them; they ride with the lift for the rest of
  the map, looking up and down at their goals.
- **Tested** (igbench, q2dm1pro/q2rdm11/q2dm1/ztn2dm3, 6 seeds, 5 bots, 5 min, no fighting): 4 moves
  in 24 matches, all "still", all real traps on replay with ig_moverec (treading water in place,
  wedged mid-air twice, pinned in a corner). No false moves. The lift case itself is rare (none in
  these matches); on 27913 for Billy to watch.

## IG-31: strafe jumping that chains -- `ig_strafe 2` and `ig_botjumpland` (off)

- **Requirement:** brain libvar `ig_strafe 2`, set from the game cvar `ig_botstrafe` (IG-11's strafe jumping, extended): a chain already
  going follows the route 300 units ahead through its bends; in the air the bot wishes toward the side
  the route bends, at the most-speed angle or at the route itself up to 75 degrees off its velocity;
  a route point behind it or closer than 96 units (it flew past) keeps the last good direction, and a
  landing just past one gets one more hop that way; coming down it asks for jump. Game cvar
  `ig_botjumpland 1`: a bot that asked for jump in the air keeps it held until it lands (the botlib
  drops jump every other frame), so it takes off again on the landing frame.
- **Why:** Billy wants bots to strafe jump when not hooking. His recording (route8, q2rdm11): in the air
  he holds forward and strafe 45-55 degrees off his velocity, gaining ~90 u/s per second, swaps
  sides near the top, carves through bends (46 degrees of view turn per hop), and presses jump just
  before he lands. IG-11 already aimed at that angle and bots gain as much in the air (+100-126 u/s
  per s at 30-50 degrees); it failed on chaining: 78% of chains ended before a second hop, mostly
  "the route turned" -- the bot overshoots the route's next point mid-jump.
- **Tested** (igbench, q2rdm11/q2dm1/ztn2dm3/q2dm1pro, 20 seeds, 5 bots, base = IG-28/29/30 on):
  chains of 2+ hops 7% -> 20%; time over 400 u/s 16.2 -> 18.6% (q2rdm11 16.7 -> 20.6%); speed
  +3.5 u/s (q2dm1 +5.7, q2rdm11 +5.0, both significant); slingshots 7.6 -> 6.1/bot/min and hooks
  -1.6/min (hops take some of their stretches); frags, accuracy, suicides unchanged.

## IG-32: `ig_climbrun` -- hook climbs let go at the top (off)

- **Requirement:** brain libvar `ig_climbrun` (bits), set from the game cvar `ig_botclimbrun` (with `ig_bothook`). 2: on a grapple route, once the hook is attached
  and the bot's origin is 8 units over the landing area's bottom (feet over its floor) within 48
  units of the area horizontally, it lets go that frame, and the pull's momentum carries it over
  the lip. 1 (experimental): within 40 units of the route's start it fires on the move once its view
  is within atan(16 / distance) degrees (2-6) of the aim and a body-sized trace clears 80% of the line
  to the anchor, instead of stopping until the aim is inside 2 degrees.
- **Why:** Billy: climbs are climbs were slow, badly placed and hung at the end. Route climbs: 74% fired from a standstill (Billy fires at ~250 u/s); after the pull the bot
  hung 0.19 s on average (29% over 0.3 s) because Q3 let go only when the pull stopped bringing it
  closer.
- **Tested** (igbench, 4 maps x 6 seeds, route climbs only, marked by `ig: climb fire`): bit 2 alone:
  hang 0.19 -> 0.06 s, hangs over 0.3 s 29 -> 5%, climbs landing on the higher level 79 -> 82%, speed
  and everything else unchanged. Bit 1: standstill fires 74 -> 6%, landings unchanged at 3 degrees (66%
  at an 8-degree tolerance: the hook landed ~40 units off the anchor), but a third fewer climbs and
  -7.6 u/s (a bot that runs past the start before its aim lines up loses the route). On 27913: 2.
- **Run-in retry (2026-11-27, bit 1 still off):** Billy: bots stop dead, then hook and get pulled, where a seasoned player keeps moving toward the anchor, and with a slow hook (LMCTF)
  he prefires. Bit 1 now: a run-in window from up to 200 units before the start (the run during the hook's flight:
  speed x anchor distance / `ig_hookfly`) to 160 past it along the line to the anchor, the route kept inside it,
  full speed only once the aim is within 15 degrees, and running on toward the anchor while the hook flies. 4 maps x
  4 seeds fighting: OSP standstill fires 71 -> 30%, speed at the fire 0 -> 222, but climbs landing up top ~280 ->
  ~170, -12 u/s, upper -3 pts; LMCTF alike. The stock grapple travel aborts and avoids a climb whenever the run-in
  strays from its start: the fix is a climb option in the planner (BOT-TRICKS T9).

## IG-33: `ig_lavarescue` -- lava, slime and pits put you back at a spawn point (off)

- **Requirement:** `ig_lavarescue 1`: damage of kind lava, slime or trigger_hurt (pits, the void) to a
  live player is cancelled in T_Damage before anything is taken, and the player is moved to a spawn
  point the ruleset picks, like a teleporter (flash, hook let go, velocity cleared): no death, no
  suicide, no frag lost. People and bots; any ruleset but the campaign. Server configs: on in instagib.cfg only, server.cfg resets it to 0. Logs
  `ig: respot <slot> lava|slime|pit at x y z`. Never onto someone: up to three spawn picks.
- **Why:** Billy: the Corkscrew mod's pit-fall recovery, which returns players without losing a frag.
- **Tested** (igbench q2rdm11, 10 seeds, 5 bots): 109 rescues, suicides 0.33 -> 0.00/min, frags/min
  3.29 -> 3.58 (no -1s), speed and deaths unchanged.
- **Fix found on the way (IG-30 too):** a body goes 10 units over the spawn spot, as PutClientInServer
  places it; at 9 the box touched the floor on q2rdm11's spots, every try read as blocked, and no one
  was moved.
- **Sound** (Billy: the rescue played the lava sound and no teleport sound): lava and slime are caught in
  P_WorldEffects as the player first touches them, before the splash sound (`IG_HazardRescueEnter`),
  so only the teleport is heard. Respot also clears the stored fall speed: the landing check in the
  same frame had turned the teleport event into a footstep. Retested: 58 rescues in 3 q2rdm11 matches,
  no lava deaths.

## IG-34: `hook_type` -- hook styles, LMCTF first (default `osp`)

- **Requirement:** `hook_type lmctf` makes the offhand hook behave, look and sound like LMCTF 6.0's:
  flies at 800 u/s (`hook_lmctf_speed`), no sky; pulls at 800 (`hook_lmctf_pull`) with gravity still
  pulling the player down; inside 120 units of the anchor the pull eases in steps (5x the distance at
  120 down to 1x at 10) so the player glides in and settles; a player hit takes
  `hook_lmctf_damage` (0: the hook lets go); the ghook model on a CTF grapple cable, blaster sparks
  where it bites, LMCTF's fire, flight (every 0.4 s), bite (wall / player) and pull (every 0.8 s)
  sounds. `hook_type osp` (default) is upstream. `ig_hookvote "osp lmctf"` turns the vote menu's
  hook row into Disabled -> OSP -> LMCTF, and `vote hook lmctf` / `vote hook osp` / `vote hook 0`
  work in the console; a passed vote sets hook_enable and hook_type. Empty = upstream's on/off row.
  server.cfg resets both, so a Config vote goes back to OSP's hook.
- **Why:** Billy wants other hook styles, LMCTF first, with LMCTF's sound and graphics, picked in the
  vote menu or set per config. LMCTF's source (packetflinger/lmctf) carries no licence: it was read
  for behaviour (speeds, the ease steps, which sound plays when), none of it is copied.
- **Assets:** LMCTF's pak4 sounds and model, extracted into `lmctf-hook.pak` (work/lmhook, never
  committed: LMCTF's assets) and installed in the gamedir; clients download it. Sounds are renamed to
  `sound/lmhook/` because LMCTF's `weapons/grapple/grfire.wav` shares its path with CTF's in baseq2
  (zacmemappak.pak), which clients would play instead. The cable model (`models/ctf/segment`) is in
  zacmemappak.pak.
- **Bots** (brain): the game passes the live hook's speeds (libvars `ig_hookfly`, `ig_hookpull`) and
  `ig_slingup`. The brain (1) recognises LMCTF's hook model as a hook -- it saw only OSP's beam and
  Threewave's model, so every LMCTF hook read as "no hook" (climbs bit 1% of the time); (2) scales the
  slingshot's OSP-tuned times and speeds to the live hook (flight timeout, latch-by-speed, "fast"
  release, pull time, stall speed, combat and stairwell pulls, pad pull) and the orphan watchdog to
  the flight time -- on OSP's 1650/975 every value is what it was; (3) on LMCTF hooks its slingshot
  anchors the same 6-18 degrees UP instead of down (`ig_slingup 100`): the pull's gravity drags a
  floor anchor's pull along the floor. Tried and dropped: flatter floor anchors, a higher climb aim
  (+32/+64), confirming a latch across a frame.
- **Tested** (igbench q2rdm11 + q2dm1, 5 seeds each; vs the brain before):
  OSP unchanged in every figure. LMCTF before -> after: 238 -> 287 u/s, > 600 u/s 2.9 -> 8.8%, climbs
  landing higher 1 -> 72%, upper levels 37 -> 48.6% (OSP 48.3), frags 3.69 -> 3.77. Reference, OSP's
  hook slowed to LMCTF's 800/800 (no gravity, no ease): 300 u/s, 12.0%, 70%, 44.5% -- so the bots are
  within 13 u/s of what that speed allows, and climb as well. Slingshots/bot/min 7.6 (reference
  10.4): LMCTF's hook flies half as fast, so each takes longer.

## IG-35: `ig_botfuncwall` -- a func_wall is the map, not an obstacle (off)

- **Requirement:** `ig_botfuncwall 1` (libvar `ig_funcwall`): a Quake III bot standing on a `func_wall`
  (a brush entity that never moves) is moved as if it stood on a `func_static`: in its area, on its
  route. Off: Q3's BotMoveToGoal, which knows plats, bobbers, trains, doors and func_static only, calls
  it "on top of an obstacle" (MOVERESULT_ONTOPOFOBSTACLE) and BotAIBlocked moves it at random. Code:
  botlib/be_ai_move.c (BotSetBrushModelTypes notes func_wall models; BotMoveToGoal), game cvar in
  src/ig/ig_bot.c. Group B, trial (27913).
- **Why:** Billy: bots circle the pentagon pads on q2rdm11. Those pads are func_wall plates (66x66, 6
  high) under every item spot; instagib's items are hidden but the pads stay, and high-ground goals
  (IG-7) land on them because a pad is a slightly higher floor.
- **Diagnostics added:** `ig_movedebug 1` logs each think of a bot seeking its long-term goal ("ig:
  move": area, goal, travel type, failure, block, blocking entity, area reachabilities; `2`: failures
  and blocks only) and, 3 s into a map, every non-client entity ("igent"); the brain logs its
  high-ground points ("ig: high ground point N at x y z area a").
- **Tested (2026-11-23, igbench, q2rdm11, 10 seeds, 5 bots, 27913's settings):** no-fighting matches
  (ig_botpeace), circling (2 s with > 400 units moved inside a 96-unit circle) 437 -> 311 windows; on
  the armor pad 35 -> 0, quad pad 13 -> 0. What is left is mostly strafe chains overshooting and
  turning back (next item). Fighting matches: every figure within noise (frags 3.26 -> 3.37, rail acc
  26.0 -> 25.7%, speed 329 -> 327 u/s, suicides 0.36 -> 0.35/min).
- **All 28 instagib maps (2026-11-23):** it is the entity type, not the items: any func_wall a bot stands
  on (pads, ledges, pillar tops). Bot thinks "on top of an obstacle" on a func_wall (no-fighting, 3 x 5
  min, 5 bots, ig_movedebug 2) went to 0 on every map that had them: koldduel1 5922 (13% of bot time; its
  func_walls are not pads), q2rdm11 1431, q2rdm12 809, ztn2dm4 651, ztn2dm5 284, omf 150, in2obl 95,
  brutalo 54, ztn2dm3 19. Fighting, 140 matches: frags 4.38 -> 4.38/min, rail acc 26.7 -> 26.6%, speed
  311 -> 311 u/s, all within noise. Still left, other entity types: func_door (q2rdm12, alkdm15, jtorque,
  q2rdm4), func_plat (in2obl), func_rotating (peacefrag).

## IG-36: `ig_botclimbaim`, `ig_botclimbland` -- hook climbs the way Billy takes them (off)

- **Requirement:** `ig_botclimbaim 1` (libvar `ig_climbaim`, with `ig_bothook`): for each hook-climb
  route, once, the brain finds the SPOT (the landing floor point with the most room, near the route's
  landing area) and a FRAME anchor: a wall point above it that faces the bot's eye, sits on a flat
  part of its plane (16 units around), and from which the pull -- the player's box 4 units wider --
  carries the body over the landing floor. The climb aims and fires at it, looks at the landing
  while pulled, and lets go once the landing floor is under it. `ig_botclimbland` (libvar
  `ig_climbland`, bits) says what it does next: 1 air strafe to the spot (wish the velocity that
  reaches it in 0.6 s, braking the speed it arrived with), 2 grapple down onto the floor at the spot,
  4 let go at the first moment a gravity arc would land it, 8 hold on until the pull stalls against
  the frame. `ig_botclimbaim 2` keeps bspc's anchor with the same landing. A per-map CLIMB TABLE
  (`q3bot/maps/<map>.climbs`, server repo, made by tools/climb-table.py from the IG-37 drill) lists
  the routes where bspc's anchor lands more often; those are plain bspc. A table made for another
  .aas (its `reachsize` line) is ignored. Floor anchors are worked out but never used on a climb.
  Code: botlib/be_ig_hook.c (IG_ClimbAim*, IG_ClimbLand, IG_FrontFlat, IG_PullLands), hooks in
  BotTravel_Grapple and BotMoveToGoal (be_ai_move.c).
- **Why:** Billy: at q2rdm11's lava-room door bots hooked the side of the frame (it sticks out on
  both sides) and landed in the corner; he hooks the frame and air-strafes to the middle.
- **Tested (2026-11-24, IG-37 drill):** the door climb (route 3059), 40 tries each: bspc 100% landed,
  0/40 within 64 of the middle; frame + air strafe 100% landed, 40/40 (median 16 units). On the way:
  floor anchors from below landed 0/712; the plain push off a narrow ledge; holding to the stuck rule
  (0.6 s, "too long"); side faces. All 28 instagib maps, fresh seed, ~100,000 tries each, bspc vs the
  bot's choice with the table: landed 88.5 -> 91.3%, landings within 64 of the middle 44 -> 59%,
  better on 27 of 28 maps (brutalo -1.7). Bot matches (28 maps x 5 seeds): frags, rail accuracy,
  speed, hooks, suicides within noise; q2rdm11 upper levels 52.7 -> 58.8% (significant).

## IG-37: `ig_drill` -- the climb drill (testing aid, off)

- **Requirement:** `ig_drill 1`: the first Quake III bot is put at each hook-climb route's start
  (the game places it on the brain's `igdrillpos x_y_z_yaw` command; a bot command reaches the game
  with its first argument only), climbs, and every try is logged: `igdrill reach R try N aim A result
  up|fell|nofire|hung dist D fire T land T at x y z start x y z pick P`. `ig_drilltries` per route,
  `ig_drillaim` the aims taken in turn (0 bspc, 1 frame, 2 bspc + landing, 3 the bot's own choice),
  `ig_drillpause` between tries; `ig_drill 2` repeats one route (the nearest to `ig_drillpoint x y z`,
  or `r<n>`). `ig_drillpart k/n` drills every n-th route (OSP ends a level after an hour without a
  human, and a map takes hours of game time; igbench runs the parts side by side in seconds). While
  drilling nothing else hooks for that bot and no route is taken out. Code: be_ai_move.c (IG_Drill),
  src/ig/ig_bot.c (IG_DrillCommand). igbench now copies a map's `.climbs` and `.route` with its .aas.
- **Why:** Billy: asked for a bot to be reproduced hooking at that spot -- matches only
  climb each route now and then; the drill gives every route clean tries, side by side.

## IG-38: `ig_botstrafeplan` -- strafe chains plan ahead (off)

- **Requirement:** with `ig_botstrafe 2` and `ig_botstrafeplan 1` (brain libvar `ig_strafeplan`), a
  strafe-jump chain reads the route ahead and starts only with a 400-unit runway clear of sharp turns,
  narrow gaps and lava; it keeps hopping only while the first of those is further than half a second
  away at the bot's speed, and stops (lands and runs) before it.
- **Why:** Billy (2026-11-23): bots lose control in chains; flying up q2rdm11's lava-room stairs they
  turn left and momentum carries them into the lava.
- **Tested (2026-11-24):** q2rdm11, 10 matches: lava rescues 0.52 -> 0.335/bot-min, air collisions
  6.64 -> 5.48/bot-min. 28 maps: neutral except time over 400 u/s -1 point (the narrow-gap check is too
  strict; loosen it). Trial on 27913.

## IG-39: `ig_botarcsafe` -- a flight check before letting go or hopping (WIP, off)

- **Requirement:** `ig_botarcsafe 1` (libvar `ig_arcsafe`): before a slingshot or fight hook lets go,
  or a strafe hop, the brain simulates the flight; it holds on (up to 0.8 s) or skips the hop when the
  flight would end in lava or slime or a drop of 400+. Hooks ignore wall knocks (holding for them cost
  fight hooks 12 u/s); strafe hops also refuse a wall at more than 350 u/s.
- **Why:** the lava trips IG-38 leaves (q2rdm11: after strafe hops 24, slingshots 21, climbs 10, fight
  hooks 8 in 10 matches).
- **Tested so far:** q2rdm11, 10 matches: neutral (lava 0.335 -> 0.328/bot-min, speed unchanged).
  The check flies a straight hop while the chain steers in the air; next it must follow that steering.

## IG-40: the movement planner (WIP, branch `planner`)

- **Requirement:** one planner replaces the trick-by-trick movement control (most of `ai_ig_sling.c`,
  the climb landing): each think it lists options (run, hop, slingshot to a few anchors, climb, let go,
  hold), simulates each 1-2 s with Quake II's movement and the hook pull, scores progress along the route,
  speed kept, landing room and hazards, and picks among the near-best with personality weights. Every
  trick in `BOT-TRICKS.md` is kept, produced, or dropped on purpose there.
- **Why:** Billy (2026-11-24): the fixes had become spaghetti, one patch per trick per hazard (IG-29, 38,
  39 and the climb tables are the same missing piece: knowing where a move ends).
- **Step 1, done -- a predictor that matches the game.** `ig_predcheck 1` (brain libvar, testing aid)
  replays each bot's real inputs from 1, 5 and 10 thinks back and compares with where it really is
  (`game_q3/ai_ig_pred.c`). q2rdm11, 3 matches, median horizontal error:

  | ahead | stock Q3 predictor | same, Q3 bugs fixed | Q2 pmove port | position + velocity * t |
  |---|---|---|---|---|
  | 0.1 s | 2.3 | 2.1 | 0.2 | 2.3 |
  | 0.5 s | 39.7 | 39.4 | 0.9 | 61.7 |
  | 1.0 s | 124.5 | 120.0 | 1.8 | 199.9 |

  The stock predictor (be_aas_move.c) collides with the navigation mesh and has ground and water
  friction swapped and gravity right only at 0.1 s steps (`aas_ig_q2phys` fixes those, off by default;
  it barely helps). The port (`game_q3/ai_ig_pmove.c`, from Q2PRO's pmove, GPL) uses real map traces:
  1.6 us and ~5.7 traces per 50 ms step. 80% of 0.5 s predictions are within 8 units; the rest are
  mostly hook pulls (90% with hooks off), then jump pads, movers and other players.
- **Step 2, done -- the hook and the rest of the body.** The simulation now fires the hook from the hand,
  flies it once per 0.1 s game frame at `ig_hookfly` (sky only with `ig_hooksky`), and after each pmove
  sets the pull as GrapplePull does: OSP at `ig_hookpull`, 425 inside 64; LMCTF (`ig_hookstyle 1`, a new
  libvar from the game) with a frame of gravity and the glide-in. Also ducking (Q3 crouchers: 100 u/s,
  box top 4), and jump pads and teleporters flagged by navigation area (`pad`, `teleport`), not
  simulated: the planner takes a pad's landing from the navigation file. A bot tells its own hook by
  its hand (`IG_OwnHook`: the hook's old_origin, which the game re-projects to its owner every frame);
  for that the LMCTF hook now keeps old_origin (`FL_OLDORGNOTSET`; old_origin is not sent to clients
  for a model, so nothing changes for players). Windows right after a teleport or respawn are skipped
  (Q2 holds a player still there). q2rdm11, 3 matches, share of predictions within 8 units:

  | ahead | all | no hook | hooked throughout | hook fired or let go |
  |---|---|---|---|---|
  | 0.5 s, OSP hook | 96.3% | 97.6% | 86.8% | 92.3% |
  | 1.0 s, OSP hook | 91.0% | 93.6% | 71.8% | 85.5% |
  | 0.5 s, LMCTF hook | 96.2% | 97.4% | 88.3% | 93.7% |

  Medians 0.5-1.6 units. Cost: 2 us and 6 traces per 50 ms step.
- **Step 3, v1 -- the planner** (`game_q3/ai_ig_plan.c`; game `ig_botplan` -> libvar `ig_plan`, off).
  From the ground: run (the stock route move), strafe-hop, or slingshot to one of 12 anchors (3 yaws
  around the route x pitches 20/8 down, 8/25 up; 200-900 units, solid, sky only with `ig_hooksky`).
  In the air: the same, flown on; flicked last think: fire. Hooked (our hook): let go, let go and hop,
  hold 1/2/3/8 more thinks. Each is flown 1.2 s in IG_Pmove with the input the bot would send (route
  wish on the ground, the strafe-jump angle toward the route in the air, the jump pressed while coming
  down, the game's `ig_botjumpland` hold) and costed: time + the navigation's travel time from where it
  ends - 0.35 s per 300 u/s carried along the route + 0.15 s per hard wall hit + a hook price
  (`ig_planhookcost`, 0.5 s at affinity 0.55 since v1.3, was 0.3, scaled by the bot's hook affinity). Lava or slime touched,
  or a pit or lava under where it comes down: out. A pick among those within 0.06 s of the best, hooks
  weighted by affinity; the option under way is favoured by 0.04 s. Steps back for anything the
  navigation does itself (ladders, lifts, climb routes, pads), and keeps for now: the jump-pad hooks
  (IG-13), the lava escape, the fight hook (IG-10), now checked by the simulation before it fires and
  before it lets go (`IG_PlanFireUnsafe`, `IG_PlanHookUnsafe`).
  **The guard** (`IG_PlanGuard`, every think, battle nodes only): an input the planner did not make
  -- a fight's dodge -- that would reach lava, slime or a pit within 0.5 s is changed for the nearest
  safe one (no jump; turned 45/90/135 either way; still). Combat strafing walked bots off q2rdm11's
  walkways: most of what the planner left.
  **Found on the way:** the adapter's roaming-view clamp (be_interface_q2.c, 45 degrees from the walk)
  turned flicks off their anchor -- 64% of the planner's hooks flew past (now skipped when the planner
  set the view: `IG_PlanViewSet`); a flying hook's direction is the one it was fired along.
  Diagnostics: libvar `ig_plandebug` 1 (decisions), 2 (also every think: `igpl`, `igfire`).
  **Measured** (5 bots, skill 3, trial settings of 27913, vs the same without the planner):

  | | current build | planner |
  |---|---|---|
  | q2rdm11 (10 matches): lava trips / bot-min | 0.335 | 0.167 |
  | q2rdm11: upper level % | 58.6 | 66.5 |
  | q2rdm11: speed u/s | 327 | 344 |
  | 28 maps (3 each): speed u/s | 309 | 330 |
  | 28 maps: over 400 u/s % | 15.4 | 19.7 |
  | 28 maps: upper level % | 27.7 | 31.1 |
  | 28 maps: frags/min | 4.40 | 4.60 |
  | 28 maps: hooks/min (Billy 18) | 12.4 | 16.9 |
  | 28 maps: rail accuracy % | 26.5 | 26.2 |
  | 28 maps: suicides/min | 0.14 | 0.09 |

  Worse only on brutalo (platforms over a void: 301 -> 285 u/s, falls 1.21 -> 0.93/min): the guard
  turns fight dodges away from the edges. Cost: a 5-minute match takes ~4 s instead of 1.4 s (about
  1% of a core per bot at real speed).
- **v1.1 (same day):** (a) options are scored where their momentum is spent: after the 1.2 s, the
  route is run on (up to 1.5 s) until the bot is on the ground under 330 u/s. v1 scored speed at the
  1.2 s mark with a bonus; a slingshot's speed fades after the let-go, so its score worsened every
  think as the mark slid on and 45% of flicks never fired (the next think's fire cost +0.05 s on
  the flick's prediction, p90 +0.72; now -0.09, p90 +0.19 -- one think is 0.1 s). (b) A flick
  commits: its fire next think is favoured by 0.25 s (`PLAN_COMMIT`). (c) The planner decides once
  per think (a node switch ran it twice; a second call could fire along a view not yet sent).
  (d) A simulated run stops where the route takes a step it does not model (gap or barrier jump,
  ladder, lift, climb, pad, teleporter) and is scored from there: it walked off brutalo's and
  q2rdm4's gaps and was ruled out as a pit (q2rdm4 upper 18.2 -> 22.5%, now level with no planner).
  (e) The pull hop (T3) is an option while hooked on the floor; the simulation rarely finds it pays.
  28 maps: 309 -> 330 u/s, frags 4.40 -> 4.62, hooks 17.4/min, suicides 0.14 -> 0.08.
  brutalo (8 matches): the guard costs upper level 34 -> 28% and 303 -> 281 u/s for falls 1.22 ->
  0.87/min (guard off: 32%, 299 u/s, 1.17; libvar `ig_planguard 0`, testing).
- **v1.2:** pits. bspc makes a `trigger_hurt` (a pit's death zone) lava in the navigation file, where
  the map has none; the simulation now treats an area the navigation file calls lava or slime as lava,
  and flies a fall out to its landing (up to 2.5 s) instead of tracing 1000 units down -- tltf2's and
  brutalo's voids have a floor below the death zone. 28 maps, route planner vs no planner: suicides
  0.14 -> 0.05/min (-64%), frags 4.40 -> 4.65, 309 -> 332 u/s, hooks 17.3/min.
- **Fight movement (built, off: libvar `ig_planfight`, default 0).** `IG_PlanFight` in place of
  BotAttackMove: 14 dodges (strafe either side square/in/out, with and without a hop; in; out) flown
  0.8 s against the enemy where it is, costed by speed across the enemy's line, peeking (in sight while
  the rail is loaded, out of it during the 1.5 s reload, from the bot's own shots), range, height; kept
  0.3-0.8 s. All bots on it: kills and deaths both -8%, rail accuracy 26 -> 22.5% (everyone is harder
  to hit), upper level -4 points. Head to head (`ig_pfodd 1`: odd clients on it, 28 maps x 4, 6 bots):
  K/D 0.99 vs 1.00 stock, pit falls 0.11 vs 0.29 a bot, 6% fewer fights. Even, slower-paced, worse
  positioned: left off until it values position (high ground, cover) better.
  **2026-11-25, position and range** (head to head, `ig_pfodd 1`, 28 maps x 5 seeds, 6 bots; read
  against a NULL run with stock fights for all -- the odd/even split alone gives odd K/D 0.94-0.96 vs
  even 1.00-1.03, the slots draw different characters). New libvars, all default to the old scoring:
  `ig_pfroute` (cost per second of travel to the long-term goal, from the goal stack), `ig_pfhigh`
  (high ground, was a fixed 0.03), `ig_pfnear`/`ig_pfnearat` (cost per think per 1000 units beyond
  `nearat`). Finding: the old fight planner lost on AIM, not position -- rail accuracy 21.9% vs 24.9%
  null -- because it never closed in (stock walks to 140 units; a rail's aim error is an angle).
  Ruled out by test: sideways-speed reward, hops, peeking, and leading the aim by the bot's own
  velocity (`ig_aimlead` 0.05/0.1 s: level / worse; removed). Route 0.3 and high 0.1 alone: upper
  level back to null, K/D unchanged. Best: `ig_pfroute 0.3 ig_pfhigh 0.1 ig_pfnear 0.3 ig_pfnearat 200
  ig_pflat 0.3`: odd bots vs null over 5 seeds: K/D 0.946 vs 0.954 (level), kills/bot 25.5 vs 23.4
  (+9%), rail acc 28.1 vs 25.0%, suicides 0.15 vs 0.35/bot (-57%), contacts +11%, 353 vs 334 u/s,
  upper level 25.6 vs 28.5%. A faster, closer fight at the same K/D; still off (Billy to watch).
  Bench data work/fight, script work/plan/fightvs.py.
  **Stances** (`ig_pfstance 1`; Billy: bots should not always close in: with the railgun, angles and keeping distance matter): each fight (new enemy, or every 3-6 s) picks a
  range to hold -- close 250, mid 550, long 900 (+-150 free), odds from aggression: close 0.15 + 0.5a,
  long 0.45 - 0.4a; `ig_pfnear` then prices distance either side of it. Same 5 seeds: K/D 0.951 (null
  0.954, always-close 0.946), kills/bot 21.4 (23.4 / 25.5), rail acc 22.2% (25.0 / 28.1), suicides 0.17
  (0.35 / 0.14), upper 26.5% (28.5 / 25.6). Range sets the pace, not the K/D. On 27913 for Billy.
- **No jumping in place** (`ig_planhopmin`, libvar, default 250 u/s; 0 = off). Billy (27913): bots hopped in place with nowhere to go; jumps should serve movement. Measured (8 maps x 2, `ig_moverec 2`, a jump = leaving the
  ground at 200-300 u/s up from under 100 u/s across): 1530 such jumps (3.2/bot-min), mostly landing
  hops after a slow landing, the stock fight move's jumps (jumper trait), fight-planner hops and the
  planner's hop option (after a respawn). Now: on the ground the hop and landing-hop options need 250
  u/s, fight hops too, and a last check on the final input (IGX_NoStandingJump) drops any jump the
  planner, fight planner or stock fight move set under 250 u/s -- keeping the slingshot's start and the
  route's own jumps (ledges, gaps). 1530 -> 350 (-77%); of those left, 200 are slingshot starts whose
  hook fired, 141 (0.3/bot-min) starts that changed their mind. Frags 4.43 -> 4.47, 337 -> 340 u/s,
  hooks, upper, suicides level.
- **Pad top (WIP, off: libvar `ig_planpadsling`).** Billy recorded his pad trick (2026-11-25, q2rdm11,
  work/hook-live/billy-route-2026-11-25.log; a jump pad, then a hook, then strafe jumps to cross the map fast): the vertical pad at (1551, 763) throws him straight up (718 up, 91 across);
  rising he turns ~150 degrees; just past the top (falling at 214) he hooks LEVEL and far along the
  upper walkway (4 up, a wall ~480 out; 0.30 s hook flight), a 0.27 s pull to 938 u/s, lets go still
  rising, clips the walkway wall (706 kept) and hops it 4 times with no frame on the ground (jump
  held before each landing), ~2000 units at 706 u/s. Built: in a pad flight the planner runs in pad
  mode (IG_PlanPadTop): the route from the pad's landing (or toward the goal), "run" = ride the pad,
  and once a flight, below 150 u/s up (`ig_planpadtopvz`), slingshots to IGA_PADTOP anchors (+-16
  yaw, 6 down to 12 up, 300+ units, walls allowed; price x `ig_planpadmul` 0.3), simulated like any
  option; the old end-of-arc hook stands down while it is on. q2rdm11/campgrounds/tltf2 x 6: 45
  pad-top slingshots in 862 launches; distance in the 3 s after a launch 1010 -> 1031 (noise). WHY
  so few: the bots never take Billy's pads -- 0 launches from (1551, 763) and 1 from its twin
  (-880, 973) in 6 q2rdm11 matches. These pads push straight up with no landing of their own; bspc
  made no reachability through them (the twin is the pad bots got stuck bouncing on, IG-42). Next:
  pad reachabilities for vertical pads (apex -> floors reachable by air control or a hook).
- **Billy's line, drilled** (IG-43 pad drill route mode: `ig_paddrillstart 1418_738_96_0
  ig_paddrillgoal -963_1087_280 ig_paddrillreach 4060 ig_paddrillvia 300_1110_344`, one bot, peace).
  Billy, watching: one hook to start the speed, then strafe jumps to keep it. Found and fixed (libvars, default on):
  `ig_planplainlandhop` -- the landing-hop option pressed jump only after a hook's let-go, so on a
  plain flight it was "run" and the bot landed flat; `ig_planpadover` -- a pad's flight ends at its
  first landing (a landing hopped at once kept the stock pad travel "finishing", the next hop was
  flown in pad mode, no landing hop: 808 -> 396 u/s); `ig_planlandhopbonus` 0.25 -- in the air at
  400+ u/s the landing hop is the habit; `ig_planfasthook` (`ig_planfasthookdiv` 150) -- above 450
  u/s a hook's price grows with speed. Drill (2 x 5 min): median 7.1 -> 6.2 s (best 5.0; Billy ~5.5),
  walkway average 497 -> 583 u/s (Billy 706), extra hooks after the pad's 2.3 -> 1.5 a try, fast
  landings hopped 79%. The extra hooks now come after speed is lost (98 of 126 at 200-600 u/s),
  mostly where a hop comes down on the face of the walkway's raised step (x ~590: 790 -> 255 u/s);
  Billy's hops land on top of it. Steeper hook prices changed nothing. 28 maps x 2 (all four vs
  none): everything level (334.6 vs 333.5 u/s, frags 4.84 vs 4.81, hooks 14.5 vs 14.2/min).
- **The view in a strafing flight** (`ig_planflightview`, libvar, default 2). Billy on the drill:
  the model ended up strafe-jumping backwards. With no enemy the view was the stock
  look-ahead (or a random roam spot), clamped near the push direction -- 70-90 degrees off the
  travel at speed -- and chased a target that jumped around at its 360 deg/s limit: the model spun,
  facing backwards in 43% of fast frames, 79 degrees off the travel (median). Now, on a flight the
  planner steers above 250 u/s: the travel, leaning a tenth toward the push (mode 2; mode 1: 45
  degrees from the push), level. Drill: backwards 43 -> 2%, off the travel 79 -> 9 degrees (Billy's
  route: 5), walkway 583 -> 643 u/s, median 6.2 -> 6.0 s. 28 maps x 2: level (frags 4.81 vs 4.77,
  rail acc 26.1 vs 25.9, to contact 2.77 vs 2.82 s). Diagnostic: libvar `ig_viewdebug 1` logs
  `igview` (view, ideal, move direction) each think.
- **Hop chains everywhere** (Billy: chain the route with strafe jumps and hooks; first, hop every fast
  landing). Roaming (peace), 4 maps (q2rdm11, campgrounds, q2dm1, ztn2dm3): 52% of landings above 350
  u/s were hopped (Billy nearly all). Of the flat ones: ~500 "run" (or "let go") picked by chance
  over a near-equal "hop the landing"; ~100 landings that came inside the think while still rising
  (steps, stairs), before the jump went down; ~260 with jump down in the step that landed -- Quake II
  checks the jump at a step's start -- and "run" on the next think. Now (libvars, default on): in the
  air at 300+ u/s, or on the think after a landing with the hop pending, a "run"/"let go" pick gives
  way to "hop the landing" unless that is 0.5 s worse (`ig_planairhop`, `ig_planairhopspeed` 300,
  `ig_planairhopmargin` 0.5); still rising but down within the think, a delayed jump (released the
  first half-think, pressed the second; `ig_planlatejump`; EA_IGMove jump 2). Same 4 maps: hopped 52
  -> 72%, average chain 2.0 -> 3.4 hops, chains of 3+ 23 -> 50%. 28 maps x 2 with fights, on vs off:
  level (334.3 vs 333.1 u/s, frags 4.77 vs 4.76, suicides 0.08 vs 0.07) except brutalo, suicides
  1.08 -> 1.27/min (interval excludes 0): its edges.
- **Corners** (Billy, watching roaming bots on 27913: bots ran into the walls at corners instead of curving round them; the hops before q2rdm11's railgun overlook hit the wall before
  turning). The route's way was the next step's start -- a corner -- until within 40 units of it.
  Added a look-ahead (`ig_planlook`, `ig_planlookdist` 500): once a think, the route walked on
  through plain walking steps, the farthest point in a straight line (body trace raised a step,
  floor under the line, no lava/slime) steered at by the decision and the simulation until reached.
  Neutral alone (air wall hits 14.5 vs 14.1/bot-min). The hop habit was the wall-hitter: roaming, 4
  maps x 2, 3 bots -- no habit 53% hopped / 10.3 air wall hits per bot-min; habit unchecked 71% /
  14.1; habit only where the hop's simulation hits no wall (200+ u/s lost) within the first 4 thinks
  (`ig_planwallsoon` 4, default) 59% / 11.9; within 7: 56% / 10.8. A fast bot barely turns in the
  air (~30 deg/s at 600 u/s): a hop just before a corner carries it into the wall. Billy hops and
  curves: how he sets a turn up is the corner recording still to make.
- **Billy's corner recordings** (2026-11-25, no bots, no hooks: work/hook-live/billy-corners-2026-11-25.log,
  billy-corners2-2026-11-25.log; 13 + 25 turns). Gentle turns (50-75 deg) he hops through, on the
  ground 13-35%, keeping 300-390 u/s; sharp turns in open space (109 deg at 460, a U-turn at 486) he
  also hops through, 0-12% on the ground; sharp tight ones he stops hopping before -- on the last
  hop forward released, side key only, the view turned ~55 degrees in the air -- lands and turns on
  the ground (610 -> 130-180 u/s), then rebuilds. Room decides, not the angle. Billy vs the bots
  (roaming, 50 ms samples): fast landings hopped 66/59% vs 58%, average speed 382/396 vs 333, air
  wall hits 6.5/2.8 vs 11.9 per minute: the bots hop as often; they hit walls 2-4x as often and are
  ~60 u/s slower. A corner check on the hop habit (`ig_planturnhop`: no habit hop when the route
  turns more than N degrees within a hop's reach): 70 -> wall hits 10.4, hops 54%, 324 u/s; 100
  (default) 11.5 / 57% / 332; off 11.9 / 58% / 333.
  Billy's 55 turns matched with bot passes (q2rdm11, peace, 6 x 10 min, same spot and headings in/out):
  per turn Billy in 394 / low 288 / out 385 u/s, ground 33%, wall hits 0.05; bots 402 / 234 / 388, 35%,
  0.23 -- close, except the corners the bots enter far faster (U-turn 477 1616: 726 vs 432; 1674 883:
  630 vs 148) and hit. Two thirds of the bots' air wall hits come within 1.5 s of a hook let-go,
  mostly at 700+ u/s: slingshots into corners. A heavier wall penalty everywhere (`ig_planwallmul`
  2/4) makes bots cautious all round (hops 56 -> 53/48%, 330 -> 321/314 u/s); only after a let-go
  (`ig_planreleasewallmul`, default 3): roaming 4 maps x 2 -- air wall hits 11.5 -> 7.6/bot-min
  (Billy 3-6), slingshots 16.8 -> 12.8/bot-min, 330 -> 319 u/s, hops 56 -> 49%. 28 maps x 2 with
  fights: slingshots 5.27 -> 3.82/bot/min and hooks 14.5 -> 12.8/min (both intervals exclude 0),
  330 vs 335 u/s, frags 4.71 vs 4.79 (noise). For Billy to judge on 27913.
- **v1.3: hook price 0.3 -> 0.5 s.** Billy on 27913 (in2obl): bots bots hooked random walls instead of following the paths. in2obl, 8 matches: slingshots 2.9 (no planner) ->
  8.0 (0.3) / 5.6 (0.5) / 3.6 (0.8) a bot a minute; neutral tie-breaking among near-equal options
  (`ig_planhookpick 0`) changed nothing. 28 maps at 0.5: hooks 14.8/min, slingshots 5.8/bot/min (old
  code 5.1), 326 u/s (no planner 309), frags 4.58, suicides 0.05. At 0.8: 12.5 hooks/min, 318 u/s.
  Per map and per style later, from Billy's recordings.
- **v1.4: anchor classes.** Billy: more slingshots, fewer random wall hooks.
  A flat price cut both. Anchors now come in three classes, priced apart: SLING (along the route,
  +-12 degrees, 6/12/18 down, 250+ units: his slingshot, price x `ig_planslingmul` 0.3), UP (25 up,
  only where the route climbs 48+ within 500 units: stairwell/ledge, x `ig_planupmul` 1), SIDE (40 off
  the route, 8 up or down: a corner turn, x `ig_plansidemul` 2). The slingshot line names the class.
  28 maps vs no planner: slingshots 5.1 -> 7.2/bot/min, hooks 12.4 -> 16.3/min, of the planner's hooks
  77% sling, 13% up, 11% side; 322 u/s, frags 4.62, suicides 0.05. in2obl: sling 71%, slingshots 2.9 ->
  5.2/bot/min (at slingmul 0.5).
- **v1.5: slingshots hook the floor.** Billy on 27913 (q2rdm4): still random wall hooks instead of running. Of q2rdm4's slingshot-class hooks, 575 of 898 were walls ~400 units out (a
  corridor's end or turn): from the eye on the ground, 12 and 18 down meet the floor inside the 250
  minimum, so only 6 down survived and it often met a wall first. Now SLING anchors are 4/8/12 down,
  180+ units at the flick (the bot jumps before it fires, so the hook bites further), and must be
  floor or a wall 600+ units out. q2rdm4 (6 matches): 741 floor, 72 far wall; 287 -> 306 u/s vs no
  planner, slingshots 3.9 -> 6.8/bot/min. The slingshot line says floor/wall/ceiling.
- **Open: "pull hop".** Billy: pull hops start the fastest movement. The let-go speed
  depends on how the pull ends (q2rdm11): a jump in the let-go step keeps ~930 u/s, a let-go in the
  air 720-850, on the floor 180-560 (friction takes the first step: OSP's pull SETS the velocity each
  step, so a hop during the pull is wiped at once). Hopping through the pull (delayed jump every think)
  put bots on the floor more (40 vs 31%); one jump at the let-go scored ~1.1 s worse in the planner (it
  flies 1000+ units down corridors into walls). Billy may mean something else: waiting for his recorded
  demonstration (27913, chat start/stop). Experiment kept as work/plan/pullhop-experiment.patch.
- **WIP: Billy's slingshot, from his demo** (27913, 2026-11-25, 5 marked tries, 8 ms commands). He
  jumps 130-200 ms before firing, fires in the air 10-19 down, the hook bites 160-290 ms later, he lets
  go 80-180 ms after the bite STILL IN THE AIR (860-940 u/s), has jump down before he lands (off the
  floor again within 8 ms), and hops on, holding 860-930 u/s for a second or more. The "fast start" is
  the start of this slingshot (Billy: counts slingshots and fast starts as one move); "pull hop" (hopping
  during the pull) was a wrong reading of his older data and is shelved. Built so far: a landing-hop
  option (`landhop`: jump down coming down), made sticky once chosen and part of every planner let-go
  unless unsafe; a flow value (`ig_planflow`, s per 300 u/s of average speed kept over the flight);
  the planner keeps steering its own flight through a fight that starts mid-air and lets go of its own
  hook there. Planner slingshots, q2rdm11: landing hopped 18 -> 34% (Billy 100%), let-go speed 673 ->
  757 (Billy ~900), let go in the air 50% (Billy 100%), 0.5 s later 310 -> 315 u/s (Billy ~900); 336 ->
  347-355 u/s overall, BUT lava trips 0.195 -> 0.29/bot-min (the mid-fight flight handling hops and lets
  go unchecked): not deployed. Next: let go before the pull drags to the floor; simulate the mid-fight
  flight like everything else; then hop chains at speed.
  **Then:** (a) every 50 ms pulled along the floor costs (`ig_planpullfloor` 0.25 s) and a simulated
  slingshot lets go when the floor is within a think's fall -- let go in the air 50 -> 98%, let-go speed
  673 -> 939 (Billy ~900); (b) the mid-fight flight is simulated before it is steered or hopped, and its
  hook let go only when that is safe; (c) a landing hop is decided with every let-go and favoured like
  a flick's fire (`PLAN_COMMIT`) until it is done, on the ground just after touchdown too -- through the
  simulation: forced, it hopped 77% of landings but doubled wall hits (4.5 -> 8.1/bot-min), raised lava
  trips and cost 13% of frags; (d) slingshot options are flown with that finish (`ig_planslinghop`), so
  anchors whose line has room to hop score best. q2rdm11, planner slingshots: landing hopped 39% (Billy
  100%), 0.5 s after 327 u/s (Billy ~900), lava 0.173 (v1.5 0.195), frags 4.02 -> 3.79, speed level.
  Checked properly, most landing hops at ~940 u/s on q2rdm11 meet a wall or a turn: Billy picks lines
  with room; the planner does so only where the simulation finds one.
  **Two old behaviours the planner had dropped, back:** a reposition urged after a kill or two misses
  (IG-10) is taken while travelling as a strong reason (0.5 s) to hook away now, and spent (it had been
  left pending until the next fight); a fight hook's let-go hands its flight to the planner, which hops
  the landing through its simulation (the old IG_Hop after every fight-hook let-go only ran in the old
  slingshot step). q2rdm11 (6 matches): lava trips 0.173 -> 0.104, the rest level.
- **Strafe jumping (2026-11-25).** Billy wants it like his. His route8 session, no hook for 1.5 s:
  chains of ~4 hops from 330 to 542 u/s (best 737), +58 u/s a second, 31% of the time over 400. Bots
  (planner): 300 -> 344, +2 u/s a second, 1% over 400. Two causes: (1) `IGX_AirWish` wished along the
  route when it lay within the strafe angle -- along the velocity above 300 Q2 adds nothing; now
  always at the strafe-jump angle (acos(285/speed)) on the route's side, so a straight run swings
  across it; (2) 40% of air time is in fights, where the planner's flight steered along the velocity
  and the stock attack move gave no input: now, airborne in a fight and not hooked, the bot strafes at
  that angle with the side swapped every think (flown first, as everything). Measured per think: 10-30
  degrees off the velocity +14 u/s, 30-60 +11. q2rdm11 chains 300 -> 386 u/s (still ~3 hops: they end
  sooner than Billy's). 28 maps vs v1.4: 322 -> 334 u/s, over 400 17.4 -> 20.1%, frags 4.62 -> 4.44 and
  suicides 0.05 -> 0.08 (both within noise, both the wrong way). Next: longer chains.
- **Strafe skill per bot (2026-11-25).** Billy: a mix of strong and weak bots in one game. The theoretical limit (perfect angle, a jump every landing frame, from 300 u/s): 540 u/s after
  500 units, 664 after 1000, 823 after 2000, 933 after 3000; 50 ms and 8 ms steps give the same limit.
  A bot's wish holds for two 50 ms pmoves, and the one-step best angle acos(285/v) adds +12.3 a think at
  350 u/s where the two-step best (39.6 degrees) adds +23.6: `IGX_StrafeAngle` uses the two-step best
  (a table by speed, made once) and, for a skill s < 1, the wider angle that adds s times it. The skill
  is characteristic 50 (`CHARACTERISTIC_IG_STRAFE`, read with `Characteristic_IGFloat`, which is silent
  when it is unset) or 0.45 + 0.45 x (jumper + attack skill)/2; libvar `ig_planstrafeskill` 0..1 sets it
  for all (testing). Measured, planner strafing at 330-380 u/s: skill 1.0 +22 a think, 0.65 +15, 0.45 +10
  (targets 23.6 / 15.3 / 10.6). Stock bots at bot skill 3: 0.56 (Ranger) .. 0.84 (Xaero); Billy ~0.65.
  28 maps vs the build before: over 400 u/s 20.1 -> 21.8%, the rest level.
- **Next:** fight movement that values position; the pad tricks as options; richer options (turn and
  stop hooks, side-wall stair hooks); then tuning from Billy's recordings and the verification pass.

- **T6 stairwell slingshot aimed along the wall (2026-11-28, `ig_planstairwall`, default 1):** Billy fires his stair
  ceiling hook parallel to the stairwell's side wall so the pull is straight; the bots aimed along the route, 5 deg into
  the wall on ztn2dm3, and came out 50 units off his line. A side wall within 160 units whose run is within 20 deg of
  the route now sets the up-hooks' aim. ztn2dm3 drill from the stairs: aim yaw -174 -> 179, top of the stairs at
  y 764 -> 792 (Billy 792-816), run 3.2 -> 3.0 s; Billy approved it. (A finer fan of up-hook aims, tried first, made
  far-wall slams 65 -> 81%: removed.)
- **T13 corner turn hook (2026-11-28, tried, removed):** Billy's corner hook on ztn2dm3 (6 tries): flying at
  620-860 u/s, 100-170 units short of the wall where the route turns, a floor hook 20-29 deg down and 75-90 deg toward
  the turn, held ~0.5 s, out at 730-920 the new way. Offered in the air at 500+ with a wall ahead within 400, held
  0.5/0.7 s, the planner seldom took it (6 -> 7% of drill runs; it priced each 1.5-18 s worse than landing). Removed
  at Billy's call in the clean-up; his recording stays.
- **Fight planner (`ig_planfight`, removed 2026-11-28):** dodges scored for peeking and position (`ig_pf*`), off since
  2026-11-25 (even with the stock attack move head to head). Removed at Billy's call; IG_PlanFight keeps only the
  planner's own flights in a fight (IGX_FightFlight). 28 maps x 4 after the clean-up: frags 4.60, 336 u/s, hooks
  12.3/min, slingshots 6.2/bot/min -- unchanged.

- **Map-change fix (2026-11-29):** the brain's clock (FloatTime) restarts with each map, and the planner kept its
  per-bot times from the map before, which then lay in the future; "decided this think already" (`decided`) held for
  the whole next map, so the planner replayed one stale decision. Seen on 27914: q2ctf1, the first map, 12.7% of bot
  time over 400 u/s, the four maps after it 0.2-2.3% (benches, always fresh maps: 7.6-24.5%). IGX_NewMapCheck clears
  a bot's planner state when one of its times is ahead of the clock (ai_ig_sling.c's state always had this guard).
  Offline, 10 min of q2ctf1 then a map change: the second map 12.0% (a fresh start 12.5%). Affects every mode with
  the planner, 27912's instagib included, from the second map of a session on.
  Since then `igbench.py run --prerun N` plays N frames, changes map (to the same map) and measures after it, as a
  server's second map: a check for state carried across maps.

## IG-41: `ig_chasespeed` -- a speedometer for chase cameras (off)

- **Requirement:** `ig_chasespeed 1`: a spectator chasing a player sees that player's horizontal speed
  as small text under the "Chasing" line (`612 ups`; OSP: xv 44 yb -51, others xv 0 yb -60). It rides
  on the chase layout (UpdateChaseCam, g_chase.c), which is then sent every frame instead of every 32
  frames -- about 60 bytes a frame per spectator, and not while a scoreboard or menu holds the layout.
  A statusbar stat would have been the big HUD digits. Code: src/ig/ig_hud.c.
- **Why:** Billy (2026-11-25): a speedometer for chase modes, out of the way, near the chasing text -- to watch bots' (and players') speed.
- **Tested:** on 27913 by Billy.

## IG-42: `ig_botpadbounce` -- off a pad that bounces a bot straight up (off)

- **Requirement:** `ig_botpadbounce 1` (libvar `ig_padbounce`): in BotMoveToGoal's airborne branch, when
  no reachability is being finished (stock: no input at all), a bot that has been in the air 1 s with
  under 50 u/s across steers along its route from the area it is in (or straight at its goal when that
  area has no route). Logs `ig: padbounce c area a reach r at x y z` once per bounce run.
  Code: botlib/be_ai_move.c IG_AirNoRoute.
- **Why:** Billy (2026-11-25, 27913, peace mode): several bots stuck on a jump pad. The q2rdm11 pad at
  (-880, 973, -32) throws a bot straight up; one that drops onto it from the upper level has no pad
  reachability (its area 1250 has no route), lands back on the pad every launch and never touches the
  ground, so it never picks a route: frozen for good. Others then stood on it (three stacked at zero
  speed). The stuck watchdog (IG-30) ignores bots giving no input, so it never fired.
- **Measured:** q2rdm11, 6 bots, 4 seeds, peace off and on, `ig_moverec 2`: bots frozen 2+ s with no
  input 1+3 -> 0+0; the fix fired twice in 8 matches, both on that pad. Frags, speed, hooks, upper time
  unchanged (all inside the noise).
- **Tested:** on 27913.

- **Fight hooks halved (2026-11-26, IG-40 tuning).** Billy on 27913: bots grapple the walls too much, overused. His hooks (919 recorded): short taps, anchor 327 units away and 28 below; 34% anchored 64+ above him.
  Bots' (860): anchor 557 away, 81 above; fight hooks (incl. repositions) were 35% of them, 80% high on walls.
  New libvars (defaults = old constants): `ig_fighthookchance` 0.5, `ig_fighthookidle` 0.03, `ig_fighthookcooldown`
  2.5, `ig_repokill` 0.4, `ig_repomisses` 2, `ig_repomisschance` 1. 6 maps x 3 seeds, fights: 0.25 / 4 s / 0.2 /
  0.5 cuts fight hooks 4.88 -> 3.01 a bot-minute, all hooks 12.8 -> 11.1, frags, accuracy, speed level (on 27913);
  a quarter (0.1 / 6 s / 0.1 / 0.25) 1.75 a minute but -13 u/s.

- **Fight style tried, dropped (2026-11-26).** Billy (27913 logs with bots recorded, 377 shots) vs bots, 2 s around a
  shot: speed 283 vs 286, airborne 33 vs 52%, back key 8 vs 28%, strafe flips 1.1 vs 2.3 a second -- but on the
  ground only the flips are level (most bot flips are the air strafe swapping sides per hop), and by body motion
  near an enemy he and they move alike (moving frames: toward 38 vs 41%, across 38 vs 35%, away 24 vs 24%; range
  ~500 vs ~450). 97% of bot shots come from the Battle_Fight node. A replacement for BotAttackMove (strafes held
  0.6-1.3 s, a stance range kept by circling, jumps only when moving) left those figures level and cost frags
  4.11 -> 3.60 and rail accuracy 23.9 -> 20.4% (6 maps x 2): removed (source kept out of tree). Remaining real
  gaps: airborne when shooting (35 vs 53%), view on the travel direction (58 vs 49% of moving frames).

- **Pad flights: view and air control (2026-11-26, libvars `ig_planpadview` default 1 and `ig_planpadair` default 0,
  with the planner).** Billy on 27913, q2rdm11's twin pads in the big room: bots spun in pad flights; they should face where they land unless doing a trick or shooting,
  and not landing on the best spot. In a pad flight the planner did not steer, so the view fell to the roam
  clamp, which follows the stock pad steering's push as it swings; and that steering (BotAirControl) pushes at
  full strength at a landing predicted without the push, so it overcorrects (one bot drifted 240 units east into
  the side wall and fell to the floor). Now: the last 128 units onto the pad (`ig_planpadviewnear`) and the
  flight look level at the pad's landing (IG_PlanPadView; an enemy, a hook's flick or the planner's own steering
  first); in the flight, unless the pad top hooks, the push is the one of 17 (none, 16 directions) whose
  simulated flight lands nearest the landing (IG_PlanPadAir; below it priced x3, lava out). q2rdm11, peace, 5
  bots, 16 seeds, off vs on: twin-pad flights landing up on the ledge 56 -> 76% (24/43 vs 19/25); view vs
  travel 49 -> 26 deg (flights with no hook: 49 -> 10 deg). Still: the view turns ~150 deg/s on hook-free
  flights (the turn at the launch). On 27913.
  **Air control dropped (2026-11-26):** Billy, with both on: bots missed the landing more often than before; with the view only he found the pads much better. The bench had shown no
  loss (hook-free flights landing within 160 units: old 84%, both 88%, view only 86%, 12 seeds), so the miss is
  one the bench does not count. The stock steering is back; IG_PlanPadAir removed 2026-11-28.
- **Pad flights everywhere (2026-11-27, libvar `ig_planpadfight` 1):** Billy: bots hit the pads but steered away from the landing and missed more often than not. The drill (a
  clean run-up, no fight) landed q2rdm11's twin pads 100%; in fights only 56% of hook-free flights made the
  ledge, the air steering 114 deg off the landing on the misses. Two causes: the fight node runs no travel, so the
  stock attack dodge steered the flight; and a bot that runs over a pad on its way elsewhere steered by its own
  route's air control toward its goal. Now every pad flight not on a pad route, in a fight or not, is steered by
  the pad's own air control (BotAirControl) to the landing of the pad under it (IG_PadLaunchEnd: its jump-pad
  route), the aim and shots go on, and no fight hook starts mid-flight. 16 fight matches: hook-free flights making
  the ledge 56 -> 78%, steering off the landing on the made ones 70 -> 32 deg; 28 maps x 4: all level.
- **Pad flights, the rest (2026-11-28, libvar `ig_planpadkeep` 1):** the misses left were route pad flights with an
  enemy about (11 of 11 hook-free misses in 16 fight matches): the pad-top slingshot runs the whole planner in pad
  mode, and when it picked "run" or a hop instead of a hook it still took over the air steering -- along the route
  beyond the landing, for speed -- and pushed the bot off the ledge (the input 67 deg off the landing; the stock pad
  air control, replayed on the same flights, steers onto it). Now pad mode moves the bot only for its own hook (the
  pad-top slingshot fired or under way); otherwise the stock pad air control keeps the flight. q2rdm11 twin pads,
  16 fight matches: hook-free flights making the ledge 79 -> 94% (56% before IG-40's pad work), pad-top slingshots
  42 -> 80% (5 flights); 28 maps x 4: all level.
- **Look-ahead fix (2026-11-26):** IGX_LookAhead filled its route points with `VectorCopy(r.start, pts[n++])`;
  VectorCopy is a macro that evaluates its target three times, so n moved 3 per copy, x/y/z landed in different
  points and the writes ran past pts[16]. FreeBSD's stack protector aborted the server the first time a bot planned
  (Billy's own build); on Linux the look-ahead silently read bad points. Fixed (separate n++); no other Vector* call
  in game_q3/, botlib/ or the game side has a side effect in an argument. 28 maps x 3 seeds, trials on: time over
  400 u/s 19.8 -> 21.0% (significant), units/s 325.6 -> 328.0, frags, suicides, hooks level.

## IG-46: `ig_botgapjumps` -- routes that jump gaps (folded into `ig_botnav`)

- **Requirement:** `ig_botgapjumps 1` (libvar `ig_gapjumps`, read at map load; IG_GapJumpsAtLoad in
  botlib/be_ig_jump.c, after IG-43's pad routes). (1) **Reprice** (`ig_gapjumpreprice`, default 1):
  every bspc TRAVEL_JUMP that is level (within 48 units of height, 32+ across) over a floor -- not
  lava, slime or nothing -- and whose flight (AAS box, 300-400 u/s, the jump velocity) lands in its
  area costs flight + `ig_gapjumpprice` 0.3 s when that is cheaper than bspc's price. (2) **Add**:
  from each grounded area's centre, 16 directions to the floor's edge, a floor at the same height
  40-`ig_gapjumpmax` 260 units on, same cluster, no route between the two areas yet, the same floor
  test and flight: a TRAVEL_JUMP route, the narrowest per pair of areas, appended as IG-43's are (no
  route number changes). Debug: `ig_gapjumpdebug 1` lists both (the watch-point levels 2/3 removed 2026-11-28). `ig_botroutemomentum` (be_ig_route.c, x0.6 the walking
  time of a straight crossing up to 20 degrees of turn, unchanged from 70) is built but not measured.
- **Why:** Billy (2026-11-25): bots should find fast lines like his q2rdm11 pad-and-walkway route
  themselves (wants such lines found automatically). The route
  from the pad's landing went down into the pit and up the teleporter because bspc priced the
  walkway's two gaps (x 1072-1232, y 1091 and y 408-432) at 7.28 s and 37.28 s; the only crossings
  bots made were improvised hooks and fast strafe hops (Billy 2026-11-26).
- **Measured:** q2rdm11: 19 jumps repriced (both walkway gaps 7.28 s -> 1.0 s), 7 added; route from
  the pad landing (area 141) 9.47 -> 3.28 s. Pad-to-walkway drill (`ig_paddrill`, start 1418 738 96,
  pad reach 4060, goal -963 1087 280, one bot, peace, 6 seeds): off 4/144 finished (the rest timed
  out), on 165/165, median 10.3 s from the drill start (Billy's line 5-6 s: the next gap). q2rdm11 5
  bots x 12 seeds fighting: all level (upper +1.2 pts, in the noise). 28 maps x 4 seeds: everything
  level, no map changed significantly. Added per map: 0-21; repriced: 1-60. On 27913 from 2026-11-26.

## IG-49: `ig_links` -- measured link times (tried, removed 2026-11-28)

- **What:** `ig_linklog 1` logs every move a bot makes from one area into the next ("igl <from> <to> <ms>");
  `server/tools/linktable.py` turns igbench logs into `maps/<map>.links` (header "areas <n>", then "<from> <to>
  <median ms> <samples>"); `ig_links 1` loads it at map load (botlib/be_ig_links.c). igbench takes tables from
  `$IGLINKS`.
- **Why:** Billy (2026-11-28): no per-jump training: bots should spot an opening and take it when it pays. In fights bots took momentum jumps 0.02 times per bot-minute; the routing prices
  every step at walking speed.
- **Measured** (tables from 28 maps x 6 roaming matches, ~30 000 moves each; fights 28 maps x 4 with IG-47/48):
  pricing each measured route at its time: frags -0.35/min, -8 u/s, time to contact +0.37 s (the area a bot
  stands in keeps the walking price while its neighbours got cheaper -- the planner's inconsistency IG-46 hit);
  only cheaper: the same. One speed factor per area (measured / estimated, 0.3..1.5, its crossings and the walk
  in it alike): all level (frags 4.60/4.60, +1 u/s), momentum jumps 62 -> 36. Route momentum (IG-46) on top of
  everything: hooks -0.95/min, slingshots -0.8/bot/min. Offering momentum jumps from 380 u/s instead of 500:
  level, jumps unchanged (62). So the routing's prices are not what keeps bots off these lines: their goals and
  routes seldom pass them. Kept, off; the next idea is local -- see the opportunity near the bot, not in the route.
- **Removed (2026-11-28, Billy: asked to keep it tidy):** be_ig_links.c, its hooks, the `.links`
  files (never installed), `server/tools/linktable.py`, igbench's `$IGLINKS`; with it IG-46's route momentum
  (`ig_botroutemomentum`, be_ig_route.c's pricing and the start-leg hook): tried twice, no gain. be_ig_route.c kept only the pad drill's route debug print
  (removed 2026-11-28 with it). Rule since: a per-map file type only where the data cannot be computed at
  map load, one type per feature, its loader and tool named in its spec entry -- today only `<map>.climbs`.

- **2026-11-28, ztn2dm5 drill and Billy's ztn2dm3 stair recording** (`work/hook-live/billy-ztn2dm3-stair-ceiling-2026-11-28.log`):
  - *Roll fix:* a bot's first take-it-or-not roll (`ig_fastjumpchance`) came 8 s into a map, so no bot took a momentum
    jump before then; now it rolls on the first ask.
  - *Measuring:* most crossings are made by the planner's own landing hop and never reach the `ig: fastjump` log, so
    that log undercounts. Counted as airborne crossings of the gap, the ztn2dm5 drill (start -700 940 344, goal
    -1053 260 248) crosses in ~50% of runs at ~700 u/s; the rest: ~22% too fast and heading ~25 deg too far west
    (the west-side line, often into the wall), 8% hooked across, 8% slow, 7% the ramp.
  - *Clean-up (2026-11-28):* removed the switched-off pad-flight air control (IG_PlanPadAir), `ig_fastjumpnoacross`,
    the pad dump (`ig_paddumpx/y`), the gap-jump watch point, the drill's hard-coded walkway route print and with it
    be_ig_route.c; 28 maps x 4: identical (frags 4.60/4.60, 336 u/s).
  - *Tried, removed:* lip anchors along the jump's own line (250/400 past the take-off): 50 -> 53%, within noise;
    a coast that hops its landings (the planner's look-ahead after a let-go): predicts 1.5 s far better on ztn2dm3
    (136 -> 57 units off, speed bias -610 -> +3) but chose worse (28 maps: -4 u/s, time over 400 -1.3 points).
  - *Outcome check* (libvar `ig_planoutcheck 1`): each fired hook logs `igpout` -- the planner's predicted position and
    speed 0.5/1.0/1.5 s on against the real one. 28 maps roaming: median 28 units off at 0.5 s, 56 at 1.0 s, 98 at
    1.5 s. `ig_plandebug 5`: every option and its cost while flying fast (`igopts`).
  - 28 maps x 4 fighting with all of the above: level (frags 4.60/4.58, 336 u/s, no map significant).

## IG-85: the red armour for whoever is near (2026-12-09; brain libvar `ig_raany`, game_q3/ai_ig_ra.c)

B7, items. Billy: any bot that is close and knows it is up should get it; a carrier if it is on its way home. Before
(12 q2ctf1 matches, `ig_itemlog 1`): 186 pickups of the red armour (64 368 -144), 15.5 a 10-minute match of up to 30
(it is back 20 s after a pickup) -- most on armour errands of attackers and midfielders, 21 as the stock nearby item
(within 1.5 s of route; 1 s on an arm trip).
- Known up: seen there -- in front (90 degrees each side), within `ig_rasee` (1500) units, in the clear, its entity
  sent (a taken item is not), as the quad's look (IG-67); seen taken, it is gone to that bot till seen again; a
  sighting counts for `ig_raaware` (15) s.
- Close: route there and on to the task's goal (IG_ArmTaskGoal) at most `ig_radetour` (300, 1/100 s) over the task's
  route; no task goal, 3 s there. A carrier: at most `ig_radetourfc` (150) over its way home, and no farther from home
  there. Not the runner going in, the capture dash, a defender locked on to their carrier, the chase run, a quad run.
- An errand ahead of escorts and the arm-up (BotLongTermGoal, after the interceptors), kept till touched, seen gone or
  `ig_ratime` (6) s. Chase line "red armour". `ig_ralog 1`: igra lines.
- 12 matches (seeds 101-112) against the same set without it: red armour pickups 14.67 -> 18.17 / 10 min (sig.);
  747 errands (17 by carriers), 452 reached, 173 seen taken first, 118 out of time; median detour 0.2 s. Captures
  7.33 -> 7.25, carriers killed 16.5 -> 17.25, frags 0.85 -> 0.88, home flag unguarded 15.7 -> 17.2% (none sig.).

## IG-84: the carrier backing out of a losing fight (tried, removed; 2026-12-08)

Billy: the enemy team often hangs about our base; a carrier there should not fight to the death holding the flag but
evade if it can (not run around scared). Carrier deaths by what the carrier was doing (12 q2ctf1 matches, today's set,
igbrain status): 198 lost, 121 in Q3's battle retreat (moving to its goal while shooting), 20 in the standoff's overrun,
22 in roam/re-arm; by place 69% between the bases, 11% at their own base, 20% at the enemy's.
Built (`ig_fcflee`, with `ig_hold`): in a standoff, in our base or within 3 s of it, a carrier losing a fight (health +
armour under `ig_fleehp`, or `ig_fleedmg` lost in 2 s, an enemy seen in 2 s) took the overrun spot as its goal for 10 s
after the last hit, with no item detours, shooting only enemies within 60 degrees ahead. 12 matches each, against the
same set without it:
- `ig_fleehp 60 ig_fleedmg 50`: 71 back-outs (at a median 52 health + armour): 42 lost within 15 s, 25 survived,
  4 captured. Own-base deaths 10.9 -> 12.5%, carriers killed 16.5 -> 16.7 / 10 min, captures 7.33 -> 7.83 (ns).
- `ig_fleehp 100 ig_fleedmg 30`, only with no mate seen in 2 s: 84 back-outs (median 79): 48 lost within 15 s, 26
  survived, 10 captured. Own-base deaths 10.9 -> 11.9%, carriers killed 16.5 -> 17.5, captures 7.33 -> 7.58, pickups
  captured 31.3 both (ns); health + armour 2 s before death 61 -> 69 (sig.: they died less hurt, not less often).
Removed at Billy's call (no help). Own-base deaths are a small share; most carriers die between the bases.

## IG-83: the quick way down (2026-12-08; brain libvar `ig_plandropland`, ai_ig_plan.c)

B7, items on ledges; Billy asked for a quick hook down off them. His recording (work/billy-ctf1-grapple-down-2026-11-29.log,
the second of three): off q2ctf1's red rockets-and-cells ledge he jumps off the open (north) side at ~360 u/s, fires in
the air, the hook bites the floor where he lands, held to the floor: 1.3 s from the edge, 2.0 s from (815 123 824).
Drill (IG-43's route mode, one bot, peace, `ig_paddrillstart 815_123_824_70 ig_paddrillgoal 937_462_520`): grapple-downs
on (IG-51) median 2.9 s, a plain drop 2.0 s (4 health). Why (`ig_plandebug 7`): the navigation's way off is the ledge's
east end (bspc made no drop over the north side), the grapple-down aims were that drop's landing -- hidden behind the
ledge's own edge from where the bot stands -- so the forced hook was a ceiling slingshot east, 250 units past and back.
The simulation moved along the route until the fire, so a run at a spot off the route was not an option at all.
- `ig_plandropland 1`: at a drop (on the ground, or in the air over one), aims at the floor spots where the bot wants to
  be -- the goal if it is below, and the route's points below the drop within `ig_plandroplandpath` (900) units, 96 to
  `ig_plandroplandreach` (700) across (beyond the 0.6 s cap on other drop hooks: the simulation prices the flight). Each
  gives three options: toward the spot (a jump from the ground), the hook fired 1, 2 or 3 thinks on, aimed from where
  the bot is then, held to the floor (`lead` in the option; no sight test, the simulation flies the hook from the fire).
- Drill: median 2.9 -> 2.0 s (quartiles 2.2-3.1 -> 1.9-2.0), ~1000 runs each, no fall damage. It still hops east along
  the ledge before the fire where Billy goes straight off the north side; the time already matches his.
- 12 q2ctf1 matches each (seeds 101-112): captures 6.92 -> 7.33, carriers killed 14.7 -> 16.5 / 10 min, fall damage
  1.58 -> 1.73 hp/min, frags, hooks, speed level (none significant).

## IG-82: drops at Quake 2's fall price (2026-12-08; brain libvar `ig_fallprice`, botlib/be_ig_jump.c)

B7, items on ledges. With `ig_itemlog 1` (every pickup with its spot): q2ctf1's two rockets-and-cells ledges (one above
each base's super shotgun, mirrors) were taken 7.8 and 7.7 times a 10-minute match on the blue side, 3.0 and 2.8 on the
red, almost all on top-up and re-arm errands. Errand log (`ig_armdebug 1`, 6 matches): 63 errands for the blue ledge,
11 for the red. Candidate log (`ig_armdebug 3`: every top-up candidate's route there, on to the task and the detour):
getting up either ledge ~3.5 s, but from the red ledge on to the task 6.9 s against 3.8 -- the errand's 5 s detour cap
cut it. The navigation file (scratchpad aasreach.py: the reachabilities out of an area): each ledge has a 240-unit drop;
blue's lands in water, 0.8 s; red's on the floor, 8.6 s -- bspc prices walk-offs as Quake III's falls (rs_falldamage5
and 10 past its fall deltas), where Quake 2 takes about 4 health for that drop.
- `ig_fallprice P` (hundredths of a second a point of damage; 10 in CTF): at map load, every walk-off-ledge drop holding
  those penalties (not into water or onto a pad, not a lift shaft's: IG_ShaftDropsAtLoad) is priced as the walk-off and
  the fall plus P for each point of Quake 2 fall damage at the landing (speed from the fall, delta v^2/10000, damage
  (delta - 30)/2 past 30, as p_view.c). q2ctf1: 180 drops repriced (one of 184 units that hurts nothing was 7.5 s, now
  0.8). `ig_liftdebug 1` lists them (igfall). The planner still prices the real landing (IG-51 `ig_planfall`) and
  grapples down where a plain drop hurts.
- 12 q2ctf1 matches each (seeds 101-112, the full set): red ledge pickups 68 -> 150, blue 175 -> 150, power shields 40 ->
  28; captures 7.25 -> 6.92, carriers killed 16.0 -> 14.7 / 10 min, fall damage 1.46 -> 1.58 hp/min, frags level (none
  significant). Every map's drops change with it: the instagib and Deathmatch sets keep it off until benched there.
- Next (Billy): his quick way off the red ledge (recording work/billy-ctf1-grapple-down-2026-11-29.log, the second:
  a jump forward, the hook ahead and down, on the floor 1.3 s after leaving the ledge, ~360 u/s) against the bots'.

## IG-81: the quad, armed and on time (2026-12-08; brain libvars `ig_quadarmed`, `ig_quadtime`, ai_ig_quad.c)

Billy: a quad bot is armed, holds the super shotgun, or is part of a coordinated push -- no fresh respawn with no
weapons on the quad; take it more often; the quad is for the way to their base, and on the way home it is a detour a
carrier should not make. Measured first (q2ctf1, 12 matches, `ig_itemlog 1`: every pickup with its spot): the quad was
taken 5.6 times a 10-minute match at its spot (it is back 60 s after a pickup); 20 of 67 pickups by bots without a power
weapon (ammo spent on the run, or in passing, one with the blaster only), 7 with the super shotgun. Of all 97 quad
pickups (dropped quads too): our flag taken while it lasted 42% (holder 16, a mate 26), the holder died first 32%, the
quad ran out 19%.
- `ig_quadarmed 1`: a bot that is not armed (IG_ArmArmed), has no super shotgun with shells and is not on a group run
  keeps off the quad (an avoid goal on it, refreshed each think, so no item or nearby-item goal takes it there); a
  runner that runs out on the way gives the run up (`run: no longer armed`).
- `ig_quadtime 1`: a run may start before the bot thinks the quad is back, when its route gets it there by then; early
  at the spot it waits, till `ig_quadwait` (4) s past its guess (before, an early runner took the empty spot for a fresh
  pickup and pushed the team's guess a minute on). The guess keeps its error (`ig_quaderr`).
- groups/ctf.cfg sets `ig_quadfcreach 0`: no carrier detour for the quad (IG-78's).
- 12 q2ctf1 matches each (seeds 101-112, the full set), both on: quad pickups at the spot 67 -> 60 (n.s.); without a power
  weapon 20 -> 12, every one on a quad run (group runs may), none with the blaster; our flag taken while the quad lasted
  42 -> 52% (holder 16 -> 30%), captured 12 -> 16; captures 7.25 -> 7.25 / 10 min. The early start did not add pickups.

## IG-80: chase camera modes (2026-12-08; game cvar `ig_chasemodes`, command `chasemode`, src/ig/ig_chase.c)

Billy: his OSP mod had several viewpoints, and LMCTF's observers had a smooth movie-like chase and a camera looking
backwards from the player (fun when defenders chase a flag thief). Threewave CTF has one chase camera, 30 units behind
the eyes; OSP Tourney's chase (look-around, zoom, in-eyes) is in the tree but only under OSP. LMCTF 5.2 had a smooth
camera and a reverse one, compiled out by 6.0; nothing taken from it (no licence).
- `ig_chasemodes 1`: a chasing spectator (outside OSP Tourney) cycles modes with `chasemode`, or names one
  (`smooth`, `shoulder`, `eyes`, `butt`, `classic`), in that order -- upstream's last, a new chase starts Smooth
  (Billy): Smooth (110 units back, 24 up, gliding a
  third of the way each frame, looking just ahead of the player; snaps on a new target or a jump over 600 units);
  Over-the-shoulder (48 back, 18 right, along the player's view); In-eyes (12 units in front of the eyes, the player's
  view, as OSP's); Butt-cam (at the player's back, looking backwards); Classic (upstream's). Every camera is kept off walls by a trace from
  the player.
- Look-around, as OSP's chase: the mouse orbits the camera round the player (all but In-eyes), forward/back zoom
  (-20..300 units). A new mode starts centred. Classic without look-around runs upstream's code untouched; the death
  view is upstream's in every mode.
- The CTF menu (Billy): while chasing, the chase row reads "Chase Camera: <mode>"; selecting it goes to the next mode
  and keeps the menu open, and after Classic it leaves the chase camera (upstream's "Leave Chase Camera").
- Hooks: UpdateChaseCam (g_chase.c) asks IG_ChaseCam first, the chase line is sent as before; ClientThink's chase
  branch passes the command to IG_ChaseControls.

## IG-79: helpers with our carrier (2026-12-08; brain libvars `ig_escortfirst`, `ig_escortahead`, `ig_escortjoin`, ai_ig_roles.c)

B6. Billy: helpers meet our carrier on its way home -- mostly for the look of a team working together. Measured first
(q2ctf1, 12 matches, `igesc` lines from `ig_fctrace 1`: the carrier's mates within `ig_escortnear` 800 units every
0.5 s, with role, job, distance, sight): our carrier had a mate in sight 31% of its time, half of them defenders at
home; escorting midfielders were 2% of those mates. The escort job (IG-58) is rare: two thirds of the carrier's time is
a standoff, when the midfielder returns our flag, and a team has about one midfielder (0.19 escorts at a time); while
it was the job, the midfielders escorted 22% of the time and were on item errands 54%.
- `ig_escortfirst 1`: an armed bot on the escort job escorts before any top-up or railgun trip (BotLongTermGoal, ahead
  of the arm-up); unarmed, it re-arms first.
- `ig_escortahead 1`: the escort walks the carrier's own way home (its chosen way, ig_altroutes, then our stand) and
  goes to the first step at least `ig_escortlead` (1) s ahead of the carrier that it reaches no later than the carrier
  (+ `ig_escortslack` 50 hundredths), every 0.5 s; none (it is behind): it follows the carrier as before.
- `ig_escortjoin S` (15): once a second a team picks up to `ig_escortjoinmax` (1) helpers while our carrier is out of
  our base: an armed bot -- not Defense, the runner, an interceptor or the base helper, on no job or the wait job --
  that reaches such a spot within `ig_escortjoinreach` (5) s, the soonest. It keeps with the carrier S s or till the
  carrier is home or gone. The roles panel shows it as escort; `ig_escortjoinlog 1`: igjoin lines.
- 12 q2ctf1 matches each (seeds 101-112, 27914's set): first + ahead: escort-job mates in sight 0.7 -> 1.9% of carrier
  time, captures 7.25 -> 7.42, carriers killed 15.5 -> 16.9 / 10 min (n.s.). All three: about 9 joins a match, captures
  7.25 -> 7.25, returns 12.8 -> 11.5, carriers killed 15.5 -> 16.0 (n.s.). Tried: returners as helpers too -- mate in
  sight 31 -> 38%, but returns 12.8 -> 10.1 (clear), so returners keep returning. On 27914 from 2026-12-08.

## IG-78: the quad for anyone on offense (2026-12-07; brain libvars `ig_runnerquad`, `ig_quadany`, ai_ig_carrier.c, ai_ig_quad.c)

Billy: the quad holder can be anyone on offense, the carrier included -- a carrier with the quad has the edge. Before,
the quad holder never ran for the flag (it led a push) and the runner and carriers never went for the quad (IG-67).
- `ig_runnerquad 1`: the quad holder may be the flag runner and is picked first (its route time counted
  `ig_runnerquadmul`, 0.5, of itself); it still fights its way in (no grab-and-go), the push's escorts with it.
- `ig_quadany 1`: the runner may make a quad run like any attacker; a carrier takes the quad on its way home when the
  team thinks it is up, it is within `ig_quadfcreach` (4) s of route and the detour costs at most `ig_quadfcdetour`
  (3) s against the straight way home (`igquad ... carrier:` with `ig_quadlog 1`; the chase line: "quad on the way
  home").
- 12 q2ctf1 matches each (seeds 101-112, 27914's set): quad holds 55 -> 68, of them took their flag while holding it
  16 -> 22, captured 4 -> 5; captures 7.25 -> 7.25 / 10 min, frags, carriers killed level. Carriers' quad detours: 2
  in 12 matches (the quad is rarely up near a carrier's way home). `ig_runnerquad` alone: holds 42, with the flag 10,
  captured 1 (small counts, none significant). On 27914 from 2026-12-07.

## IG-77: the interceptors (2026-12-07; brain libvars `ig_interceptors`, `ig_cutoffroute`, ai_ig_roles.c)

Billy: keep a defender home, but then the midfield must intercept better. While an enemy carried our flag, midfielders
spent 59% of their time topping up or re-arming and 4% on the cut-off (IG-58), which made 1 of 135 carrier kills
(6 q2ctf1 matches).
- `ig_interceptors N` (2): while an enemy carries our flag, every second each team picks the N armed bots that reach a
  cut-off spot soonest -- any role but Defense and the second defender's job, never our carrier, never the flag
  runner, at least one attacker left on its task, an attacker counted `ig_interceptattack` (1) s slower so
  midfielders go first. They head there before any errand (BotLongTermGoal, before the arm-up).
- `ig_cutoffroute 1`: the spot is on the carrier's own route home -- its route's reachabilities walked from where it
  was last known (its own sighting, a call-out, IG-76, or else our stand at the flag's taking) to their stand, the
  first step the bot gets to before it (`ig_cutoffslack`, 0.5 s).
- 12 matches each against the same set without them: cut-off kills 2 -> 19 (11 by attackers, 8 by midfielders),
  carriers killed 21.9 -> 16.1 / 10 min (the defender no longer chases across the map, IG-75), captures 6.58 -> 7.67,
  home flag unguarded 22.6 -> 19.6%. The first version took the runner and attackers alike: bots going for their flag
  while ours was carried and theirs home fell from 3+ in 91% of the time to 52%; with the rules above 77% (none: 2 ->
  1%).
- Does the bot know where to go (Billy asked for proof)? 12 matches, `ig_interceptlog 2` (`igcut` a line per
  interceptor a second; `ig_interceptlog 1`: `igintercept`, the picks): of 1,654 cut-off spots the carrier came past
  78%; of 511 interceptor runs, 53% got in front of the carrier (nearer its home, within 700 units). Head on, the
  interceptor killed it 24% of the time: the fight is the gap now, not the place.
- Tried and removed: the carrier counted 25% faster and the bot 0.5 s early (`ig_cutoffcarrier`, `ig_cutoffslack
  -50`): in front 53 -> 43%; interceptors dropping their errand (`ig_cutofferrand`): 45%, captures 7.25 -> 8.67
  (n.s.); `ig_interceptfirst` (an armed midfielder's own cut-off before errands): superseded by this; the ambush
  (`ig_ambush 4`: an interceptor that reached its spot held it 4 s, looking back along the carrier's route) -- 12
  matches each on the full set: head-on meetings 51% both, interceptor kills the carrier 20% both, nothing within
  15 s 31 -> 33%; carriers killed 16.2 -> 14.1 / 10 min (n.s.). In a third of the head-on meetings nothing happens
  within 15 s; whether they can see each other (levels, walls) is not known. On 27914 from 2026-12-07.

## IG-76: carrier call-outs (2026-12-07; brain libvar `ig_calls`, ai_ig_callout.c)

Billy: in the 56k days teams called the carrier out with binds; he likes them made automatically. A bot that sees the
enemy carrier says where in team chat, `ig_calldelay` (0.7) s later, at most one call every `ig_calls` (3) s a team;
its mates note the carrier there in their memories (unless they saw it since), which the interceptors (IG-77) and the
returners' hunt use; human teammates read the same line.
- The words are Threewave's `%l`, said of the carrier's spot: the landmark item reachable soonest within `ig_callnear`
  (3) s of route -- one in sight before one out of it, importance only between two within `ig_calltie` (0.5) s --
  "above"/"below" it or "near", "the red"/"the blue" when the map has two, "in the water" first: `FC near the blue
  Rocket Launcher`, `FC above the Grenade Launcher`. Armour by its colour, a team's after it: `FC near the Yellow Armor
  in the red base`. No flags as landmarks and no call while the carrier is within `ig_callstand` (512) units of our
  stand: the grab is announced already.
- Billy's corrections, in order: zones and heights first (`FC mid low left`, heights by thirds of the map) read wrong
  -- q2ctf1's middle floor came out "low"; Threewave's own pick named the BFG in the pool from the centre floor (seen
  through the water, the most important item); the first call was always "near the Red Flag".
- 3 matches: 238 calls, the landmark a median 392 units from the carrier (90%: 759), no BFG calls. 12 matches with and
  without: half the cut-off plans came from a call (1,374 of 2,763); cut-off kills 25 vs 26, carriers killed 15.6 vs
  15.7, captures 7.75 vs 7.58 (level: the flag's taking predicts the carrier's way home about as well). Exact positions
  passed silently (`ig_callout`) were tried first and removed. `ig_calllog 1`: `igcall`. On 27914 from 2026-12-07.

## IG-75: the defender chases to the middle, one stays home (2026-12-07; brain libvars `ig_fclockmid`, `ig_fclockone`, ai_ig_fclock.c)

Billy: as a defender he chased only so far -- not the fastest, but the best aim and defense -- and dropped back if the
carrier was not dead by then; to the middle, but no further. The lock-on (IG-70) had no limit, so a defender followed
the carrier into their base.
- `ig_fclockmid` (0.5): the lock holds while the carrier (where last seen) and the defender are within that part of
  the way from our stand to theirs, along the line between the stands; past it the defender goes home and locks again
  only once the carrier is back inside (`ig_fclocklog 1`: "end: leash, back home").
- `ig_fclockone 1`: once the carrier is out of our base, only the defender nearest it stays locked; the other goes
  back ("end: the other defender chases").
- 12 matches: the defenders' farthest point 0.52 of the way; 102 locks ended at the line. With the interceptors
  (IG-77): home flag unguarded 22.6 -> 19.6%, defender kills of carriers 46 -> 25 (the rest fall to the cut-off). A
  leash by route time (`ig_fclockleash`, 10 s) was tried first and removed: q2ctf1's routes are long-winded. On 27914
  from 2026-12-07.

## IG-74: the team roles panel (2026-12-07; cvar `ig_hudteam`, src/ig/ig_hud.c; brain ai_ig_roles.c)

Billy wanted to see the bots' roles change with his Auto role. `ig_hudteam 1` (CTF, with `ig_hud`): top right, under
"Roles", a row per player on your team, in slot order: the name (10 characters, without the bot tag) and the role in
whole words -- a bot's as its brain holds it, with what it does for the team when that is something (`runner`,
`carrier`, `escort`, `cut off`, `return`, `wait`, `help D`), a human's as the HUD's role line reads (`Auto
(Defense)`). The bots send `ig_myrole <role> <tag>` on a change and every 5 s. It is the player's layout while nothing
else wants it (no scoreboard or menu, alive, no intermission): a `stat_string` draws one line and CTF's free stats
below 32 are spent (slots 32+ need the protocol extensions, off on our servers) -- sent when it changes, when it takes
the layout back, and every second. `hudteam` turns it off or on for the player. Placement and wording are Billy's:
right side, no abbreviations ("Off" would puzzle a newcomer). On 27914 from 2026-12-07.

## IG-73: the carrier keeps heading home (2026-12-06; brain libvars `ig_planfcback`, `ig_fcdetour`, ai_ig_plan.c, ai_ig_carrier.c)

Billy, 27914: a carrier went down the ramp, then back toward their base. The carrier trace (`ig_fctrace 1`: every
0.5 s per carrier, `igfc` -- position, route time home, goal, AI node, task, goal stack top) over 3 q2ctf1 matches:
35 times a carrier's route time home rose 2.5+ s within 2 s outside the standoff (drops from their base to the lower
level read the same and are left out, 31 then). 14 were planner hooks of 400+ units away from home: the score reads
where a 1-2 s simulation ends, speed counting for a lot, so a fast hook the wrong way could win (a 915-unit ceiling
hook took one 1100 units back). 13 were item detours: a carrier takes items within 0.5 s (stock), but the armour shards
beside q2ctf1's middle corridor share a long area with it, so "1 away" by the route, the bot ran on past them and kept
after them with home ever farther.
- `ig_planfcback` (50, in 1/100 s): a carrier more than 3 s from home takes no hook whose simulation ends with home
  more than that farther than now (IG_Plan, option loop).
- `ig_fcdetour` (100): a carrier more than 3 s from home drops an item detour (Seek_NBG, Battle_NBG) when the item is
  over that far, or home is over 1.5 x that farther than when the detour began; the item is avoided 10 s.
  `ig_fcdetourlog 1`: `igfcdetour`.
- 3 matches: turn-backs 31 -> 10 (hooks 14 -> 3, item detours 13 -> 2). 24 seeds each way (whole teams): captures
  6.04 -> 6.58 / 10 min, frags, deaths, speed level (none significant). On 27914 from 2026-12-06.

## IG-72: standstills (2026-12-06; brain libvars `ig_stilllog`, `ig_droppednow`, `ig_planwaterstall`, ai_ig_still.c)

Billy, 27914: two bots stuck in the red base, gone before anything logged where. The standstill watch (`ig_stilllog 1`,
diagnostic): a living bot that moved under `ig_stillrange` (32) units in `ig_stilltime` (3) s logs `igstill` -- place,
area, how long, AI node, task, goal, route time, enemy, blocked time, speed, the chase line -- and `igstillroute` (the
route's next three steps and a trace to the first). The start of the oddity check. What it found on q2ctf1:
- Dropped flags: the item goal of a dropped flag stays where it was first seen; bots stood on the spot of a flag
  already moved on. `ig_droppednow 1`: the goal follows the entity's current origin (be_ai_goal.c), and a returner
  within 48 units of it for 2 s skips it for 10 s.
- The quad's spot (IG-67): a bot on the spot with the quad gone marks it gone (on by default with `ig_quad`).
- The middle pool ledge (-248 680 -40): bots, carriers too, sat 12-18 s at 0 u/s with a clear swim route, none with
  the planner off. The planner's water hooks pinned them under the surface and fired again. `ig_planwaterstall` (1.5):
  a bot in water (or afloat) that stays within 32 units that long gets the stock swim for 2 s, hook released. Speed
  was the wrong test (afloat, they bobbed at 0-57 u/s). Tried and dropped: a dive or jump input after 1 s (pool stalls
  10 -> 6), and no swim fire while slow (no effect).
- 6 matches: standstills 47 -> 19, 6 s and longer 11 -> 3 (all defenders on guard spots, as meant), pool stalls
  10 -> 0. On 27914 from 2026-12-06.

## IG-71: the railgun again (2026-12-06; brain libvar `ig_armrailfirst`, ai_ig_arm.c)

Billy, 27914: bots no longer went for the railgun. q2ctf1, 3 x 10 min: 4.7 railgun pickups / 10 min (9.7 on
2026-12-01), 13 railgun trips against 304 rocket top-ups. The railgun trip (from the bot's own base, no route-time
limit) started only when the bot needed nothing, which at the base hardly ever came now: spawns arm up and take
armour there (`igrail`, `ig_armraildebug 1`; 28 looks in 3 matches); and the arm-up itself priced the railgun 2268 times,
89% past its reach (`ig_armreach`, `ig_armreachpower`: the railgun is 8-10 s from a base). With `ig_armrailfirst 1`:
a bot at its base with a power weapon takes the railgun trip though armour or health are still wanted (a look every
0.5 s), and the top-up look takes the railgun before an ammo top-up unless rockets are under `ig_armrailrockets` (10).
Railgun pickups 4.7 -> 11.0 / 10 min, captures 5.0 -> 5.3 (3 matches each). On 27914 from 2026-12-06.
- Also (IG-70 fix, same day): a locked defender stood still under a carrier last seen in the air (the 3D distance to
  the spot never came under 96). Now the spot is reached level with it, in its area, or `ig_fclocklast` (5) s on; then
  it searches their base's hiding spots as returners do. Billy also saw one wait at the bottom of a q2ctf1 lift the
  carrier had ridden up (the plat up, ~3.5 s): the ride is the quickest way there, left as is.

## IG-70: a defender locks on to the enemy carrier (2026-12-06; brain libvar `ig_fclock`, ai_ig_fclock.c)

Billy, 27914: a defender chasing the carrier stopped to deal with others in our base; a defender that sees the
carrier should drop everything and chase it till it kills it or dies. With `ig_fclock 1` a defender (role Defense, or
on the second defender's job) that sees an enemy carrying our flag (`ig_fclockfov` 120 deg, nothing in the way) locks
on to it: no other enemy (BotFindEnemy; one it was fighting is dropped), the carrier chase (IG-61) armed or not, no
item detours, before any arm-up or errand (first in BotLongTermGoal). Out of sight it runs to where it last saw the
carrier, then on toward their stand. The lock ends when our flag is no longer carried (killed: dropped; captured) or
the defender dies (AIEnter_Respawn). Chase line `after their carrier` / `after their carrier: last seen`.
- q2ctf1, 3 x 10 min: 74 locks, ended by death 35, by the flag 38. Locked time (`ig_nodelog`): enemy the carrier 72%,
  none (out of sight) 28%, anyone else 0%; retreat node (the chase run) 65%, seek 26%, fight 4%.
- Head to head (48, `ig_fclockteam` 1/2): captures 3.00 vs 3.19, returns 8.98 vs 8.06, carriers lost 9.33 vs 10.19,
  won 24 lost 21 drawn 3 (none significant). On 27914 from 2026-12-06. Unlike `ig_carrierfocus` (IG-67, worse),
  defenders only, and held till a death. `ig_fclocklog 1`: `igfclock` lock / lost sight / end.

## IG-69: the runner's kit (2026-12-06; brain libvars `ig_stack`, `ig_runnerarmed`, ai_ig_arm.c, ai_ig_carrier.c)

Billy, 27914: flag runners went in with no armour and hardly a gun; turtling is a worry, but that is not how a
player plays. Measured (`ig_runnerlog 1`: `igrunkit`, the runner's kit each time it commits to their flag; q2ctf1,
3 x 10 min): 42% had no power weapon, 44% no armour, armour 26 on average, 23% with 50 or more.
- `ig_runnerarmed 1`: only a bot with a power weapon can be the runner (none armed: no runner, the others' gate).
- `ig_stack 1`: an attacker getting their flag, still in its own half, with armour under `ig_stackarmor` (50) is not
  fit, so its arm-up takes armour as well (the arm-up's own reach and 30 s limits), for the first `ig_stackmax` (25) s
  of its life only -- it never hangs about at home.
- Same 3 matches: runner armed 100%, armour 42 on average, 50 or more 50%, none 37% (a mate took the base's). Head to
  head (48, `ig_stackteam` 1/2 one team, both switches): captures 2.85 vs 3.52, carriers lost 7.65 vs 8.15, won 21
  lost 25 drawn 2 (none significant). On 27914 from 2026-12-06: Billy's call on how a runner plays.

## IG-68: round a rotating door (2026-12-06; brain libvar `ig_doorround`, ai_ig_door.c)

The navigation file has no doors: a route runs straight through a doorway. q2ctf1's quad room has a slow
func_door_rotating (hinged at (36 710), 66 long, 60 deg/s); open, its slab lies along x 36 from y 652 to 718 and walls
off a bot coming from the west. The stock blocked handling steps sideways, into the slab again: quad runs stalled
there, jittering, until they timed out (`ig_blocklog 1` logs each block: `igblock`, the blocker and where). With
`ig_doorround 1` a bot blocked by a rotating door that is not shut (shut, touching it opens it) walks for the point
`ig_doorroundpast` (40) units past the slab's free end; past the end and still clipping it, it steps across the
slab's line the way its route goes. 3 matches of quad runs: door blocks 291 -> 142, runs that gave up 11 -> 5 of
about 17-24. On 27914 from 2026-12-06. `ig_doorroundlog 1`: `igdoor` per use.

## IG-67: the quad in CTF (2026-12-06; brain libvar `ig_quad`, ai_ig_quad.c)

Billy: the quad breaks parity and backs a push; on q2ctf1 (quad every 60 s, at (112 856 272)) bots never took it --
0 quad goals in 3 matches: it is on no route and bots only took items near their path. No perfect timing.
- What a team knows is what its bots saw: the quad on its spot, the spot empty (its entity no longer sent), or a
  player glowing with it. It comes back 60 s after it went; each bot's guess is off by up to `ig_quaderr` (10) s,
  drawn afresh each time. Never seen gone: assumed up.
- A run: a midfielder (our flag home) or attacker, not the flag runner, not returning, armed (or with the super
  shotgun), within `ig_quadreach` (10) s of route, the team's guess "up", no run or holder on the team: every
  `ig_quadevery` (2) s it goes with chance `ig_quadchance` (0.3) x a lean of its own (0.5..1.5). With chance
  `ig_quadgroup` (0.4) the team's other attackers in reach escort it. On the run: no item detours, it shoots on the
  move (retreat node, no chase). Gives up when it sees the spot empty close by, after its route time + 5 s, or dies.
  The goal is the quad's spot as a plain point (the item goal stalled ~200 units short).
- The push: the holder (their flag home) heads for their flag and fights its way in -- never the runner's
  grab-and-go; attackers, and the midfielder with our flag home, within `ig_pushreach` (12) s escort it until it is
  `ig_pushnear` (800) units from their stand.
- Chase line: `quad run`, `quad run: with the group`, `push: with the quad`, `push: escort the quad`.
- Needs IG-68 on q2ctf1 (the quad room's door). 3 matches: 17 runs, 10 quads taken (0 before). Head to head (48, the
  quad one team, runner and door fix both): captures 3.25 vs 2.83, carriers lost 8.17 vs 9.52, won 26 lost 19 drawn 3
  (none significant). On 27914 from 2026-12-06. `ig_quadteam 1/2` one team; `ig_quadlog 1` sightings, runs, pushes
  (`igquad`), 2 a trace of each run.
- Tried with it, kept off: `ig_carrierfocus` (defenders and returners fight only the enemy carrier while seen in the
  last `ig_carrierfocustime` 5 s): head to head (48) captures 3.02 vs 3.83, won 18 lost 24 -- worse.

## IG-66: returners keep to their task (2026-12-06; brain libvar `ig_taskfocus`, ai_ig_roles.c)

Billy, 27914: bots sent after our flag got drawn into deathmatching instead. Measured (`ig_nodelog 1`: each bot's
task, AI node and enemy once a second; q2ctf1, 3 x 10 min): bots returning our flag spent 8% of their time in the
fight node and 2% chasing, and 97% of those fights were with someone other than our carrier. Quake III sends a bot
getting the flag through the retreat node (on to its goal, shooting on the way) whoever it meets; returners had no
such rule. `ig_taskfocus 1`: a returner whose enemy is not our carrier retreats (keeps to the task) and never chases
it. Returners' fights 10.1 -> 1.6% of their time, 97% of what is left with the carrier. Head to head (48): carriers
lost 3.40 vs 4.29 (sig.), returns 3.67 vs 3.02, captures 3.46 vs 2.77, won 25 lost 19 drawn 4. On 27914 from
2026-12-06. `ig_taskfocusteam 1/2`: one team only.
- Attackers getting the flag (same data): never in the fight node; 32% retreat (moving on, shooting), 16% an item in
  the middle of a fight, 22% a nearby item, 27% plain seek -- the item detours next.

## IG-65: no sight through opaque water (2026-12-06; brain libvar `ig_watersight`, ai_dmq3.c BotEntityVisible)

Billy, 27914: bots on top of q2ctf1's middle and bots in its pool kept seeing each other and dove in to fight, but
the pool cannot be seen through. Quake III's visibility check traced through any water at half visibility (its
"is the surface translucent" test was `if (1)`); Quake II marks see-through water on the surface (SURF_TRANS33
0x10, SURF_TRANS66 0x20), and q2ctf1's `e1u1/brwater` has neither (flags 0x9: light, warp). `ig_watersight 1`: sight
passes the water surface only where it is translucent. Logged on q2ctf1 (`ig_watersightlog 1`, very verbose):
every check that met the pool hit 0x9 -- all blocked now. 3 x 10 min each: swimming 10.4 -> 10.8% of bot time
(most swimming is the route), fighting while swimming 1.6 -> 1.5%, frags/min 0.85 -> 0.95, captures 6.3 -> 7.0
(ns). On 27914 from 2026-12-06.

## IG-64: the CTF HUD's role line and speed (2026-12-05; cvar `ig_hud`, src/ig/ig_hud.c)

Billy wanted his role on screen without opening the menu, and a speed counter, low in the middle above the weapon
icon (not by the crosshair). `ig_hud 1` (CTF) adds two small-text status bar lines: the role as the My Role menu
shows it (`Defense`, `Auto (Offense)`, `Auto (watching)`; IG-62, needs `ig_botrolemenu 1`), right-aligned on the
right edge under the team score boxes (xr -122, yb -46), and the horizontal speed, centred just above the weapon icon
(5 characters from xv 140, yb -60; the icon is at xv 148, yb -50), rounded to 10, capped at 2000, gone at 0. The crosshair id line (the
name of the player aimed at, upstream at yb -58) moves up 12 pixels for it while `ig_hud` is on. Both are `stat_string`s in CTF's two free stat slots below 32
(16 and 31; `SID_IG_ROLE`, `SID_IG_SPEED` in g_stats.h): the 7 role lines and 201 speeds are configstrings written
once a map at the top of the general range (player names use its bottom), so per frame only two stats change.
`hudrole` / `hudspeed` turn either off for the player (a toggle, or 0 / 1); back on for the slot's next player.
Not drawn for bots, dead players or chase cameras. 0 (default): upstream's bar.

## IG-63: routes between the CTF bases (2026-12-05; brain libvars `ig_altroutes`, `ig_routelog`, ai_ig_route.c)

Billy: the bots always take the one fast route on q2ctf1 and never the water route; he wants them to change route
when it makes sense, with no rule forcing one. Step 1, measure.
- **Quake III's alternate routes** (`ig_altroutes`): waypoints on the other ways between two points
  (AAS_AlternativeRouteGoals), a random one taken first by a bot sent for the enemy flag, returning ours, or carrying
  from right at the stand. Worked out only from Team Arena's neutral flag, so empty in two-flag CTF. `ig_altroutes 1`
  works them out base to base (logged, not used: the baseline); `2` lets the bots use them as Quake III does (the
  role code's get-flag order asks for one too). q2ctf1: 7 into red's base, 6 into blue's, **none in the water**.
- **The run log** (`ig_routelog 1`): each run -- going for their flag from our base, carrying it home -- when it ends:
  `igroute <client> <time> <attack|carry> <s> <got|captured|died|changed> <team> swim <0/1> via <waypoints passed>
  cross <x y z> <swimming there>`, the cross being where it first crossed the middle (the plane halfway between the
  stands). `ig_routeprobex/y/z`: the route time between the stands through that point.
- **Baseline** (6 x 10 min, skill 4, 27914's set): carriers crossed the middle 67 times, **all on the upper level,
  none through the water**; attackers 35 times, 21 upper, **14 through the water** (40%: from where they were,
  after spawns and errands, it was the shorter way). By the bots' route times the water route costs about the same
  as the main one, stand to stand: 31.0 s direct, 31.2-33.3 s through the water (the main line's points 30.2-30.9):
  the main one wins by a hair, so every carrier takes it.
- **The ways across the middle** (`ig_altroutefind 1`, the default with `ig_altroutes`): Quake III's finder looks only
  at cluster and view portal areas and floods the ones it keeps into connected groups, one waypoint each (the area
  nearest the group's centre); on q2ctf1 the water passage joined the upper route's group. Ours: the areas within
  `ig_waysband` (96) units of the middle on a route between the stands at most `ig_waysmax` (1.25) times the direct
  one, grouped within `ig_wayslink` (256) units and `ig_wayszlink` (64) in height (water areas at any depth), one
  waypoint per group, its quickest area. q2ctf1: 7 ways into each base, 30.2-31.5 s stand to stand (direct 31.0),
  **the water one 31.0 s**. `ig_altroutefind 0`: Quake III's finder.
- **Used as Quake III does** (`ig_altroutes 2`, a random waypoint), 6 x 10 min: carriers through the water 6 of 32
  (0 of 67 without), attackers 22 of 44; but captures 7.2 -> 3.7 a match, attackers that died on the way 26 -> 38:
  a random way is often a poor one. Not kept.
- **The way by the situation** (`ig_altroutes 3`, step 2): where Quake III takes a random waypoint, the bot scores each
  way and takes the cheapest: its route time from the bot through it to where it is going; danger -- enemies its team
  saw within `ig_waynear` (500) units of it in the last `ig_waymemory` (20) s, `ig_waysight` (1.5) s each, mates
  killed there `ig_waydeath` (3) s each, fading with age; `ig_waycrowd` (1) s per mate already headed through it; a
  lean of its own, up to +-`ig_waylean` (1) s per way, fixed for the bot and the map; ways over `ig_wayextra` (3) s
  slower than the quickest left out. `ig_wayswho`: who picks (1 carriers, 2 attackers, 4 the rest).
  6 x 10 min: everyone picking, captures 7.2 -> 4.8 a match (attackers took the flag 13 -> 4 times, died more);
  **carriers only** (`ig_wayswho 1`): captures 6.5, carriers through the water 7 of 71 (home in 38 s, the upper
  level 45). Head to head, carriers only (48): captures 3.92 vs 2.73 (ns), carriers lost 3.19 vs 3.90, returns
  3.46 vs 2.71 (sig.), won 26 lost 18 drawn 4. On 27914 since 2026-12-05 (`ig_altroutes 3 ig_wayswho 1`).
  `ig_waysteam 1/2`: one team only.

## IG-62: humans in the CTF roles (2026-12-04; brain libvar `ig_rolehuman`, ai_ig_roles.c)

Billy: the roles (IG-57) went round the bots as if a human were not there -- with him defending, red had two
defenders. Once a second each human's place between our stand (0) and theirs (1) by route (carrying their flag = 1)
is averaged over about the last half minute (`ig_rolehumanwindow` 30 s; 60 until 2026-12-05, when Billy found the
switch to the middle about a minute late): `ig_rolehumandef` (0.3) or under = defense,
`ig_rolehumanoff` (0.55) or over = offense, else the middle; a new reading comes `ig_rolehumanhold` (8, was 15) s after the last at the soonest, and
none is made in the first 20 s. The humans' roles come off the team's role counts; the bots fill the rest (recounted
when a reading changes). `ig_rolehumanlog 1` logs readings (`igrolehuman`), 2 the running average too.
- Bench stand-in: `ig_rolestandin <client + 1>` treats that bot as a human, its role pinned to `ig_rolestandinrole`
  (1 defend, 2 middle, 3 attack). q2ctf1, 2 matches each, share of the match read right: defense 81%, offense 66%,
  middle 61% (misses mostly read as middle: pinned bots chase, return and hunt across the map). With the stand-in read
  as defender, its team's 4 bots went 0 defend / 1 middle / 3 attack, and back to 1/0/3 when it read as middle.
- Tried first: shares of time in our base / their base -- an attacker read as middle (most of its time is the run).
- **Chosen** (game cvar `ig_botrolemenu`, off; ig_role.c): on a team, the CTF main menu's empty row above Join
  Red reads "My Role: <role>" and opens a page with Auto (the reading above), Defense, Midfield and Offense; the
  console command `role auto|defense|midfield|offense` (bindable) does the same; `rolemenu` opens the page and
  `menu` the main menu while on a team (Threewave's `inven` opens it only before joining).
  The reading is shown to the player: a bot on its team sends `ig_rolesaw <client> <role>` (on a change and every
  5 s; the game takes its two numbers from gi.args(), since the brain's commands arrive as the name and one argument -- the first build read every reading as 0, "not yet"); `role`, the My Role row ("Auto (Defense)", "Auto (watching)" before the first reading) and the page show it, and on Auto a change is printed. A choice wins over the reading and
  lasts until changed or the player leaves. The game sends the choices as one libvar, `ig_rolepicks` (a digit per
  client slot: 0 auto, 1 defense, 2 middle, 3 offense). Checked with a stand-in chosen as Offense: its team's 4 bots
  went 1/1/2 instead of 1/1/3. Off, the row stays empty, as upstream.
- Next: orders to bots (B9) through Quake III's team-chat commands.

## IG-61: chasing the enemy carrier (2026-12-04; brain libvar `ig_fcchase`, ai_ig_fcchase.c)

Billy, 27914: chasers were slower than the carrier they chased; a defender should keep up with it while shooting
it, rockets led. `ig_chaselog 1` logs, once a second, each bot that sees the enemy carrying our flag within 2000
units (`igchase <client> <s> <node> <speed> <carrier speed> <distance> <closing> <its enemy> <on the run>`).
q2ctf1, 4 matches: those bots were going for an item 29% of the time, backing off (B2, no power weapon) 27%,
fighting 23% -- strafing about at 268 u/s, the carrier running at 291 -- and elsewhere 17%.
- **The chase run** (`ig_fcchase 1`): a bot with a power weapon (`ig_fcchasearmed 1`) whose enemy is the enemy
  carrying our flag, farther than `ig_fcchaseclose` (250) units from it, runs after it through the retreat node --
  the node that moves to a goal with the planner (strafe hops, slingshots) while it aims and fires; BotWantsToRetreat
  yes, BotWantsToChase no, the goal the carrier -- with no item detours; closer, the stock fight. 318 u/s against
  the carrier's 338. Head to head (96): returns 4.45 vs 3.68, enemy carriers lost 5.03 vs 4.23 (both sig.),
  captures 3.78 vs 3.16 (ns), won 48 lost 38 drawn 10. On 27914 since 2026-12-04.
- **Tried and dropped:** the run inside the fight node (toward the carrier, along its route home, with and without
  the planner, looking ahead while reloading): 240-265 u/s, slower than the stock strafing (295) -- not found why;
  lost 15-29 (48). Every bot chasing, armed or not: returns 4.5 vs 3.5, carriers killed 5.2 vs 4.0 (sig.), but won
  19 lost 27. Defenders, midfielders and returners only (`ig_fcchaseroles 1`), armed or not: lost 17-26.
- `ig_fcchaseteam 1/2`: one team only, for head-to-head benches.

## IG-60: B4 -- guard spots and pre-fire at our stand (2026-12-04; brain libvars, ai_ig_guard.c)

The stock defender walked onto our flag, wandered off it 3-6 s and came back: it stood where attackers arrive.
- **Guard spots** (`ig_guard`, off): while our flag is on its stand, a defender holds one of `ig_guardspots` (4) spots
  in our base that see the stand and as much as they can of the ways in, picked at map load, and moves to another
  every `ig_guardtime` (10) s, give or take 30%; at a spot it watches the stand, now and then a way in. Ways in =
  areas `ig_guardringlo..hi` (1.5..3.5) s of route from our stand on the side attackers come from; candidates =
  dry areas in our base `ig_guardmin..max` (150..900) units from the stand that see it; score = share of the ways
  in seen, up to 40 for height over the stand, less for distance from `ig_guardbest` (450). `ig_guardlog 1` prints
  them (q2ctf1 red: a ledge 113 units over the stand and three floor spots 400-500 out, each seeing 60-70% of the
  ways in). Defenders near our flag 52 -> 56% (4 matches). Head to head (48): 3.08 vs 3.56 captures, won 20 lost 25;
  closer spots, longer holds (`ig_guardtime 20 ig_guardbest 300 ig_guardmax 600`): 3.60 vs 3.42, won 20 lost 21 --
  even. On 27914 from 2026-12-05 (Billy: a human habit worth having whether or not it changes the score).
- **Pre-fire** (`ig_prefire`, off; Billy, 2026-12-04: a tactic of his in competitive play -- the flag is the one
  place an attacker must reach): while our flag is on its stand, a bot in our base (not a carrier) that sees the
  stand and an enemy coming for it (within `ig_prefirerange` 700 units, closing at `ig_prefirespeed` 150 u/s or
  more): with the rocket launcher aims at the foot of the stand and fires when the rocket's flight time matches the
  enemy's time to the stand (`ig_prefirelate` 0.35 s early to `ig_prefireearly` 0.25 s late), holding its aim
  there up to 1.5 s before; with the railgun holds its aim on the stand while the enemy is up to 1.5 s out, then
  shoots it as it arrives. Aim at the fixed point counts 0.2 more accurate. `ig_prefirelog 1` logs each.
  About 2-3 times a match on q2ctf1 (an ability, not meant to be common). Head to head (48): 3.96 vs 3.04
  captures, returns 3.67 vs 3.40, won 25 lost 20 (ns); with guard spots: 3.58 vs 3.06, won 23 lost 21 (ns).
  On 27914 since 2026-12-04. Not built: firing at the stand blind, from where enemies were last seen.
- **The second defender** (`ig_basehelp`, 1 on 27914 from 2026-12-06; Billy: one defender alone while our base
  fills up): our flag on its stand and `ig_basehelpmin` (2) or more different enemies seen in our base by the team
  within `ig_basehelpmem` (3) s (the bots' own sightings, ai_ig_mem.c), one bot comes home to defend -- the midfielder
  nearest our flag, else the nearest attacker not in their base (`ig_basehelpattack` 1) -- until `ig_basehelphold`
  (10) s after the last sighting; our flag taken, the usual jobs follow. Chase line: "help: our base";
  `ig_basehelplog 1` logs each helper. About 5 calls a match a team (1% of bot time, 28 of 33 calls a midfielder).
  Head to head (48): captures 2.79 vs 2.94, returns 2.88 vs 3.19, carriers lost 3.79 vs 3.46, won 23 lost 22 drawn 3
  -- even; kept on as a human habit. `ig_basehelpteam 1/2`: one team only.
- **Route-based pre-fire** (`ig_prefire 2`, 2026-12-05): an enemy is heading for our stand when its route time to it
  shrinks by `ig_prefirerate` (0.4) s a second or more; its arrival = route time at its speed; no 700-unit range and
  no need to be inside our base, the bot within `ig_prefirereach` (1200) units of the stand. `ig_prefirelog 2` logs
  why a visible enemy got none (`igprefireno`).
- **The pre-fire drill** (game cvar `ig_prefiredrill`, src/ig/ig_prefiredrill.c; `work/start27915-prefire.sh`): a
  bot a side; red's defender cannot die, holds only a rocket launcher and a railgun, is kept stocked and takes no
  item detours or chases, at its best guard spot watching the ways in (with `ig_guard`); blue's runner holds its
  fire and runs at red's flag from spots 800-1100 units out, kept from its first run; a run ends with its death,
  1.5 s with the flag, or 15 s, announced. 3 matches each: rockets pre-fired 31 (mode 1) vs 75 (mode 2), runners
  killed at the flag by them 0 and 0; the runner took the flag in 39 of 58 and 38 of 59 runs. The defender meets
  the runner 400-800 units out and fires at it straight; the runner arrives on the hook at speed. Billy watched it
  (2026-12-05): not a good example. **Open: whether pre-fire does anything at all** -- next, track each pre-fired
  rocket to its explosion (hit, damage, kill) over normal matches; keep, tune or drop by that.
- One-team switches: `ig_guardteam`, `ig_prefireteam`.

## IG-59: no straight-up ceiling hooks in hallways (2026-12-03; brain libvar `ig_plandropceilonly`, ai_ig_plan.c)

Billy, 27914: in q2ctf1's hallways bots grappled the ceiling straight up for no reason and hung a second. The
planner's drop anchors (IGX_DropAnchors, the grapple-down) include two ceiling anchors, 50 and 70 degrees up, for
the bot that fancies the ceiling off a drop (`ig_plandropceilchance`); they were offered every think, drop or not,
at the route class's cheap hook price (`ig_planroutemul` 0.5). Now only on a drop (`ig_plandropceilonly 1`: the
hook-only modes, whose caller found the drop, or a drop sequence). Found with `ig_plandebug 2`'s fire line, which now
also carries the planner's hook-only mode, the route's travel type and the source line that tried the anchor.
- q2ctf1, 4 x 10 min: straight-up hooks (over 63 degrees) off water and ladder routes 363 -> 198; on them 286 -> 286;
  water and ladder hooks 1302 -> 1286. 24 x 10 min: units/s 292.6 -> 291.6 (ns), carriers 334 -> 347 u/s, frags/min
  0.75 -> 0.80, hooks/min 14.6 -> 13.8 (sig.).
- Left: most straight-up hooks remaining are on water routes (route points, the water fan, the pool exit) -- by
  design. Tried and reverted: route-point hooks on dry ground only with the water within 300 units of route
  (`ig_planwetnear`): 198 -> 182, water hooks -6%.
- Seen once in 12 matches, not reproduced: a bot at (-289 806 -45) re-firing the same hook 11 times without moving.

## IG-58: role jobs, the arm-up's time and the reach limit (2026-12-02/04; brain, ai_ig_roles.c, ai_ig_arm.c)

Billy, 27914: too few bots went after our flag (blue in a standoff: the carrier, the defender, the midfielder, an
escort and one returner). Measured on q2ctf1 (10 bots, 10 min a match); "head to head": one team with the change,
sides swapped, captures and the rest per match, 95% intervals by bootstrap.
- **Role jobs** (`ig_rolejobs`, off; Billy's plan): the defender and our carrier hold our base; the midfielder escorts
  our carrier home and, our flag taken with theirs home, cuts the enemy carrier off (a spot on its route it reaches
  first; else the hunt, then the search); attackers keep going for their flag while it is home, return in a
  standoff and wait in their base while our carrier runs home (`ig_rolewait`). 24 matches against the package:
  captures 5.0 -> 6.0 /10 min, carriers 321 -> 338 u/s, flag at home 28 -> 39% (sig.); head to head (48): even,
  2.85 vs 2.62 captures. Attackers turning back to chase instead (`ig_rolechase`): lost 2.54 vs 4.52 (sig.).
  **Retested 2026-12-04 on top of the reach limit and the defender exemption, head to head (96): captures 4.05 vs
  2.67, returns 3.86 vs 3.17, carriers lost 3.72 vs 4.41 (all sig.), won 55 lost 36 drawn 5.** The arm-up's time had
  hidden it: with the reach limit bots spend their time on their jobs. On 27914 since 2026-12-04.
- **Why:** bots spent ~77% of their time on arm-up errands, in every role (attackers 83%, returners 80%, defenders
  80%, midfielders 75%; `ig_armerrlog 1` logs each errand item's end and each spell's). 43% of that time went on
  trips that ran out their 10 s, half to items over 10 s away when chosen, half close but held up by fights (over
  half their thinks fighting or retreating, 0.4 s of route a second).
- **The reach limit** (`ig_armreach` s of route; 6 on 27914, 0 = off): re-arm items only that near (the railgun
  keeps its own limit); none in reach, the bot goes on with its task and looks again in `ig_armreachwait` (4) s.
  Errand time 4600 -> 3900 bot-s a match; head to head (96): returns 4.11 vs 3.15, carriers lost 3.55 vs 4.76 (sig.),
  captures 3.00 vs 2.85, won 47 lost 36 drawn 13.
- **Power weapons reach further** (`ig_armreachpower` s, 0 = off; 12 on 27914 from 2026-12-05): an unarmed bot looks
  for a power weapon it lacks (or ammo for one it holds empty) within 12 s before the rest's 6 s (Billy: bots fought
  with shotguns, unarmed 70% of the time on 27914). 3 x 10 min: unarmed 59 -> 47% of the time, kills with the super
  shotgun 26 -> 10%, with power weapons 56 -> 81%. Head to head (48): captures 3.62 vs 2.33 (just sig.), returns
  3.42 vs 3.25, carriers lost 4.06 vs 3.98, won 30 lost 17 drawn 1. `ig_armpowerteam 1/2`: one team only.
- **Defenders exempt** (`ig_armreachdefend 1`): with the limit alone the defender gave up re-arming, stayed unarmed
  (48 -> 67% of the time) and retreated out of the base (within 800 units of our flag 54 -> 34%; `ig_deflog 1` logs
  where it is each second). Exempting its in-base items: 51%, flag unguarded 30 -> 23%; head to head against the
  limit alone (48): level. Why defenders leave at all: the stock retreat drops the task for any item on the map,
  nearby-item detours (400 units for defenders) chain, and the stock defend-away wander after touching the flag.
- **Tried and removed** (code in work/old/retreat-and-regular-guns-2026-12-04.patch): an unarmed retreat to a power
  weapon within 2 s, else the nearer of a power weapon and our flag room -- defenders near the flag 53 -> 63%, but
  lost head to head (96): captures 2.07 vs 4.26, won 24 lost 64; fighting with any regular gun instead of backing
  off -- lost (96): 2.74 vs 3.09, won 33 lost 49; only within 300 units -- 2.92 vs 3.62, won 21 lost 23 (48). Bots
  hold a regular gun without a power weapon ~29% of the time; backing off and re-arming still wins.
- **Tried and removed: the defender's leash** (code in work/old/defender-leash-2026-12-04.patch): a retreating
  defender falls back to our flag, its nearby items our base's only. No effect: near our flag 53 -> 55%, unguarded
  22 -> 24%; head to head (48) 2.96 vs 2.85 captures, won 21 lost 22. Its time away is 72% re-arming at our base's
  own items -- the railgun (951 units from the flag), rockets (780-988) -- past the 800 units the unguarded stat
  counts; the arm-up runs before the retreat's goal. Left as it is.
- One-team switches for head-to-head benches: `ig_jobsteam`, `ig_chaseteam`, `ig_armreachteam`, `ig_reachdefteam`.

## IG-57: B3 -- the stances: capture dash, get in and get out, standoff hold (2026-12-01/02; brain libvars, ai_ig_carrier.c)

The CTF Bot Ideas doc's stance table (designed with Billy 2026-12-01): a fight is an interruption like an errand, and
each task says what a bot does about enemies and items. Built on the enemy memory (IG-56's sightings, `ig_memsee`).
"Our base" everywhere = within `ig_basetime` (4) s of route from our flag stand (no hand-marking per map).

| Rule | Switch (brain libvar) | When | What the bot does | Ends | Status |
|---|---|---|---|---|---|
| Capture dash | `ig_dash` (pushed with `ig_botarm`) | carrying their flag, our flag on its stand, our stand within `ig_dashtime` (5) s of route or the bot in our base | ignores enemies (no battle nodes), no item detours, straight to our stand | capture, death, or our flag taken | on 27913 |
| Get in and get out | `ig_grabgo` (0, not pushed yet) | task get flag or attack their base, not carrying, their flag on its stand, their stand within `ig_grabtime` (4) s of route | ignores enemies, items and arm-up errands (point of no return); straight to the flag | the grab (it is a carrier then), death, or their flag gone | built, off: hurts alone (below); to be switched on with the hold and return squads |
| Standoff: roam | `ig_hold` (0) | carrying their flag, an enemy carries ours, the bot in our base | stays around our base and keeps moving (Billy, 2026-12-02: not parked on the stand): re-arms from our base when not armed or fit (an arm-up's wants, within `ig_holdarmdist` 900 of our stand); else spots in our base (areas within `ig_holdbase` 3 s of our stand, never the stand) hidden from the enemies it saw in the last `ig_holdseen` (10) s, a new one on arrival or every `ig_roamtime` (4) s | our flag back (then the dash), or death | WIP, with get in and get out |
| Hold | `ig_hold` (0) | carrying their flag, ours lies dropped (no player carries it: the HUD shows players as much) | waits at a hidden spot near our stand, ready to capture when it is returned; rethought every `ig_holdthink` (2) s, kept unless another is clearly better | as above | WIP |
| Overrun | `ig_overrun` (1, inside `ig_hold`) | at least two enemies, and more enemies than mates, seen in our base in the last 5 s | high ground in our half (outside the base, nearer our stand than theirs, the highest `ig_holdhighpart` 0.25 of those areas), away from the enemies, favouring a spot within 400 units of a mate it saw, moving on every 2 s | it sees the balance restored, or 10 s without a look | WIP |
| Return a dropped flag | `ig_returns` (0) | our flag lies dropped within `ig_returnclose` (5) s of route; the bot not carrying (before its arm-up: armed or not) | goes to touch it (stock: only as a nearby item) | returned, or out of range | WIP (B5) |
| The hunt | `ig_returns` (0) | an enemy carries our flag; the bot's task is return flag (after its arm-up: unarmed re-arms first) | makes for where it last saw that carrier (memory `IGS_CARRIER`, `ig_huntseen` 10 s); stock went to their stand | flag back, or no sighting in 10 s (then stock) | WIP (B5); together / from more than one side not built |
| The search | `ig_returns` (0) | as the hunt, with no sighting of the carrier in `ig_huntseen` (10) s | searches their base (the spots their carrier hides in): the spot reachable soonest that it has not looked at in `ig_searchrecent` (20) s and no mate searching is heading for within 300 units (different sides); a new one on arrival or every `ig_searchtime` (8) s; stock camped their stand (Billy: not literal camping) | a sighting (then the hunt), or the flag back | WIP (B5) |
| Roles by share | `ig_roles` (0) | CTF, the team's bots (humans count in the size, get no role) | each bot holds a role, the same shares at every size: defenders `ig_roledefend` (0.25), midfielders `ig_rolemid` (0.25, at least one from 3 a side), the rest attack (4: 1/1/2, 5: 1/1/3, 6: 2/1/3; Billy's option A); kept across lives, recounted when the team's size changes; the stock leader's orders are skipped (both flags home, passive, it sent 3 of 5 to defend -- Billy's turtling) | -- | WIP |
| Defender / attacker | `ig_roles` | the role | defender: defends our flag (stock defend); attacker: get flag while their flag is home, else the stock choices | -- | WIP |
| Midfielder | `ig_roles` | the role, not carrying | roams the middle (areas about as far by route from both stands, `ig_midband` 0.25 of the two times' sum, outside both bases): a new spot on arrival or every `ig_midtime` (5) s, never parked; re-arms through the errands; hunts an enemy carrier it has seen | -- | WIP; escorting our carrier not built; role hand-off (a respawn fills a gap) to decide on the coverage numbers |
| Defender at home | `ig_armdefendbase` (1) | a defender's arm-up and top-ups | items in our base only (within `ig_basetime` 4 s of our stand), not anywhere in our half | -- | built: with roles A, unguarded 26 -> 17% (sig.), captures 4.8 -> 4.2 (n.s.) |
| Gate on get in and get out | `ig_grabgate` (1, inside `ig_grabgo`) | as get in and get out | the grab goes ahead only for a bot armed (a power weapon with ammo), with health + armour at least `ig_grabfit` (100), that has not seen more enemies than mates in their base in the last 5 s; otherwise the stock attacker with its arm-up | -- | built; the package's best (below) |
| The runner | `ig_runner` (1 on 27914 from 2026-12-06) | one bot a team: of its bots getting their flag, the soonest to their stand by route (kept while it lives and has the task, unless `ig_runnerswap` 1.5 x slower than the soonest) | get in and get out from `ig_runnertime` (6) s of route, with no gate: fit or not it goes straight for the flag and out; the other attackers support and fight (Billy, 2026-12-06). Chase line `Offense (runner)`. 3 x 10 min: flag pickups 19.7 -> 25.3, captures 7.0 -> 7.3; head to head (48): captures 4.50 vs 2.27 (sig.), won 32 lost 9 drawn 7 (more runs: carriers lost 8.04 vs 4.96, returns 4.25 vs 7.08) | runner lost or task done | on 27914 |
| Hurt attacker in their base | -- | -- | (design: a way out without a fight, with the flag if close; else fight) | -- | not built |
| Escaping carrier, safe | -- | -- | (design: evade, shoot only what blocks the way out, never turn back; re-armour after 3 s unseen at our base, 6 s mid-map) | -- | not built |

Logs (testing): `ig_carrylog` (`igcarry`: a carrier's place, node, enemy, route time home, our flag's status),
`ig_attacklog` (`igattack`: bots in the enemy base), `ig_holdlog` (`ighold`: spot lists per map and each new spot).

- The capture dash, measured (2026-12-01, B3 step 2; libvar `ig_dash`, pushed with `ig_botarm`; ai_ig_carrier.c): a carrier with
  our flag on its stand and within `ig_dashtime` (5) s of route from it, or in our base, ignores enemies (BotFindEnemy
  false, out of the retreat node) and takes no item detours, straight home; ends on the capture, death or our flag
  taken. Billy: a carrier that went in and started shooting instead of capping is the case it is for. Measured with
  `ig_carrylog` (now with route time home and our flag's status) over 24 x 10 min q2ctf1: carriers in that window
  captured 97 -> 96%, median 4.8 -> 4.3 s to the capture, time with an enemy in sight 36 -> 3%, in the retreat node
  32 -> 2%; whole match captures 4.1 -> 4.5 /10 min, carry in a standoff 48 -> 33%, flag at home 67 -> 72% (none
  sig.), stuck kills 4 and 2. Kept on Billy's call (the human thing to do).
- Get in and get out, measured alone (2026-12-02, B3; libvar `ig_grabgo`, 0 -- built, off, not pushed): a bot sent for their flag
  (get flag, attack their base) within `ig_grabtime` (4) s of route from their stand, their flag on it, ignores
  enemies, items and arm-up errands (IG_GrabAndGo; with the dash, IG_IgnoreEnemies leaves the battle and nearby-item
  nodes). Libvar `ig_attacklog` logs bots in the enemy base (`igattack`). q2ctf1, 24 x 10 min against the dash
  build: visits to their base that took the flag 6 -> 29%, an enemy in sight there 82 -> 34% of the time; but flag
  pickups 7.8 -> 12.1 /10 min, flag at home 72 -> 15%, carry in a standoff 33 -> 91%, carriers killed 3.4 -> 8.8
  /10 min, pickups captured 57 -> 27%, returns by players 1.8 -> 4.8 (all sig.), captures 4.5 -> 3.5 (not sig.),
  stuck kills 2 -> 10 (4 on the red base's ladder at 1120 -68). Both flags were nearly always out: it waits on the
  standoff hold and the return squads (B5) before it can pay.
- The standoff, measured with get in and get out (24 x 10 min q2ctf1, against the dash build). First version (the
  carrier waited at one hidden spot in every standoff): carrier speed in a standoff 306 -> 190 u/s, carriers killed at
  their own base 23 -> 55%. Reworked on Billy's call (roam and re-arm while an enemy has our flag; hold only when ours
  is dropped; overrun spots fixed -- a bot mid-hop had no area, so every spot looked out of reach, and "64 units over
  our stand" found only unreachable ledges on q2ctf1): standoff carriers 305 u/s, killed at their own base 39%;
  overall flag pickups 7.8 -> 14.2 /10 min, flag at home 72 -> 19%, carry in a standoff 33 -> 88%, carriers killed
  3.4 -> 10.3 /10 min, pickups captured 57 -> 27%, returns by players 1.8 -> 5.8 (all sig.); captures 4.5 -> 4.1
  (not sig.); stuck kills 2 -> 6. Both flags stay out: next, the return squads (B5).
- The return rules (2026-12-02), with get in and get out and the standoff, 24 x 10 min: against the group without them
  returns by players 5.8 -> 5.6, captures 4.1 -> 3.3 (not sig.); dropped flags left to return on their own 0.83 -> 0.08
  /10 min. Stock returners camp their stand; the enemy carrier now roams its base, so the hunt seldom has a sighting.
  With the search too: returns 5.6 -> 5.0, captures 3.3 -> 3.5 (not sig.): a returned flag is taken again at once.
- Roles, all with get in and get out, the standoff and the return rules, 24 x 10 min against today's 27913 build:
  option A (1/1/3 at 5 a side) captures 4.5 -> 4.8, frags 0.63 -> 0.75 (sig.), flag at home 72 -> 15%, our flag
  unguarded 13 -> 26% (sig.); option B (thirds; 2/2/1 at 5 a side by its rounding) captures 3.9, flag at home 49%.
  Option A kept. Defenders at home (`ig_armdefendbase`): unguarded 26 -> 17% (sig.).
- The gate (`ig_grabgate`), 48 x 10 min (seeds 1-48): grabs per visit to their base 14% (6% today, 28% ungated);
  against the package without it: captures 4.1 -> 5.7 /10 min, pickups captured 31 -> 39%, flag at home 13 -> 31%, carry
  in a standoff 91 -> 79% (all sig.). The whole package against today's build: captures 3.9 -> 5.7 /10 min (+45%),
  frags 0.62 -> 0.74 /min (both sig.), speed level, flag at home 76 -> 31%, carriers killed 3.3 -> 8.9 /10 min, our flag
  unguarded 10 -> 18% (sig.), stuck kills 7 -> 5. On 27914 for Billy. Gated-out attackers in their base fight as
  before (enemy in sight 67% of their time there, the retreat node 40%): the hurt attacker's way out is still to build.

## IG-56: a bot's memory -- the framework (2026-12-01; step 2 of the CTF Bot Ideas doc's build order)

The 2026-12-01 design (tasks, errands and memory, in the CTF Bot Ideas doc): one memory per bot, a framework
because more entry types follow. game_q3/ai_ig_mem.c, ai_ig_mem.h:
- self: needs, each with an urgency (today weapon: not armed, and fit: health + armour under `ig_armfit`), the
  errand queue (the one under way at its head: the arm-up, a top-up detour or the railgun trip, with its item,
  start, deadline), this life's choices (the railgun roll) and timers (the cooldown after a spell ran out, the
  next top-up look); a death clears them (IG_MemNewLife, from AIEnter_Respawn).
- items and enemies: sections of standard entries -- what, where, when learned, owner, when it lapses, a value
  (IG_MemNote / IG_MemFind / IG_MemExpire); empty until their first entries (items seen empty, enemies last seen).
  Own sightings only: the owner is the bot, kept so team sharing can be switched on later.
- visible: the chase line reads the errand under way (IG-55); libvar `ig_memlog 1` logs the self section when it
  changes (`igmem <client> <seconds> need weapon 1 fit 0 errands 1: re-arm Body Armor`).
The arm-up's state (ai_ig_arm.c's private table) moved onto it with no change in what bots do: 12 seeded q2ctf1
matches (10 bots, 10 min) came out the same, frame for frame, as before the move (work/tools/samerun.py).
- Sightings, the enemy memory (2026-12-01, B3 step 1; libvar `ig_memsee`, pushed with `ig_botarm`): every think a bot
  notes each player it can see -- in its view (`ig_memseefov`, 140 degrees), not behind a wall -- in its enemies
  section: enemy or mate (`IGS_ENEMY`, `IGS_MATE`), where, when, the way it faced; kept `ig_memseenlife` (10) s
  (ai_ig_mem.c IG_MemSee; ai_main.c before BotDeathmatchAI). Readers: IG_MemSeenCount (by type, age, in our base),
  IG_MemLastSeen; IG_InOurBase = within `ig_basetime` (4) s of route from our flag stand. `ig_seelog 1`: `igsee`
  lines. Changes nothing on its own: 12 seeded q2ctf1 matches identical with it on; server time +2.5%.

## IG-55: `ig_chasebrain` -- a bot's brain status for chase cameras (testing, 2026-11-30)

Billy: when watching a bot in observer mode, show what its brain is doing, as the chase line shows its name. With
`ig_chasebrain 1` a spectator chasing a Quake III bot sees, in a column right of the chase plate (IG-41's speed under
it), the brain's line one item a row -- task (highlighted), doing or `on task`, the route step unless a plain walk
plus the planner's move, armed and weapon (2026-12-01, Billy: a column, stacked; walk, nearly constant, left out). The line:
- The role in front (2026-12-06, Billy: the chase camera should show it): `Defense: `, `Midfield: `, `Offense: `, and
  `Defense (help): ` for a bot called home as the second defender; nothing with the roles off. tools/igbrainstat.py
  strips it before reading the task.

`task > doing | route step | planner move | armed weapon`, e.g. `get flag > top-up: Rockets | hook | sling | armed RL`

- task: the standing one, kept while the bot does something else -- `carry flag`, else the long-term goal's type
  (get flag, defend, rush base, return flag, escort, help mate, camp, patrol, hunt, attack base), else `roam`;
- doing (with its ` > ` left out when there is none): what the bot does instead right now -- the arm-up (`re-arm: X`,
  `top-up: X`, `railgun trip`; IG_ArmStatus), else the AI node (`fight`, `chase`, `retreat`, `nearby: X`,
  `fight, item: X`), else a roaming bot's item goal (`item: X`);
- the travel type of the last route step (walk, lift, hook, drop, ...; botlib IG_LastTravel); the planner's move this
  think or `stock` (IG_PlanStatus); armed or unarmed (IG_ArmArmed) and the weapon in hand.

The brain builds it every think (game_q3/ai_ig_status.c, from BotAI) and sends it as the bot's own client command
`ig_status "<line>"` when it changes, at most every 0.2 s and every 5 s regardless; the game keeps the last per bot
(src/ig/ig_hud.c), ignores it from people, strips quotes. No change to the game/brain interface. `ig_chasebrain 2`
also logs each line as `igbrain <client> <seconds> <line>`; `tools/igbrainstat.py <logs>` turns those into time per
task by what the bot does, errands per bot per minute, their median length and how they end. Display and logging
only: no behaviour change. Fixed 2026-12-01: the line froze after the first map change (the brain's clock restarts
each map; the last-sent and planner-pick stamps were left ahead of it).

The team goal survives an arm-up: IG_ArmUpWanted returns before BotGetLongTermGoal's checks, so nothing clears
`ltgtype` meanwhile, and the team goal's own times (get flag and defend 10 min, return flag 3, rush base 2) outlast
a trip (at most 25 s). Tasks still change during arm-ups, from the team AI (BotTeamGoals, flag events), at the same
rate as otherwise (1.36 changes a minute during arm-ups, 1.69 on the task itself, 1.27 in fights and items).

q2ctf1, 10 bots, `ig_botarm 1` and the planner, 6 x 10 min (2026-12-01), % of each task's time:

| task | min per bot per 10 | on it | re-arm | top-up | railgun trip | fight/chase/retreat | nearby item |
|---|---|---|---|---|---|---|---|
| defend | 3.8 | 5 | 24 | 32 | 7 | 8 | 25 |
| get flag | 3.0 | 16 | 40 | 16 | 2 | 9 | 16 |
| return flag | 1.3 | 12 | 50 | 12 | 4 | 10 | 12 |
| escort | 1.0 | 11 | 44 | 14 | 7 | 11 | 12 |
| carry flag | 0.7 | 55 | 0 | 0 | 0 | 30 | 15 |

| errand | per bot per min | median s | ends: task changed | death | done |
|---|---|---|---|---|---|
| re-arm | 1.48 | 9.9 | 18% | 32% | 50% |
| top-up | 1.14 | 7.8 | 15% | 2% | 83% |
| railgun trip | 0.15 | 16.5 | 22% | 3% | 75% |
| fight / chase / retreat | 3.96 | 0.5-1.0 | 3-5% | 0-4% | 91-97% |
| nearby item (incl. in a fight) | 5.13 | 1.3-1.6 | 3% | 0-4% | 93-97% |

Bots spend most of a task's time arming up (defend 63%, get flag 58%), and a third of re-arms end in death.

Races between mates (2026-12-01): with the libvar `ig_armgoallog 1` the brain logs each arm item it picks
(`igarmgoal <client> team <t> <rearm|topup|rail> item <n> <name>`), and `tools/igbrainstat.py --races` counts a
race when a bot picks the item a teammate is still on its way to. q2ctf1, 6 x 10 min (with the BFG out): 2577
picks, 409 races (16%, 0.68 per bot per minute) -- the same rockets box 148, body armour 98, hyperblaster 35,
slugs 29, the rocket launcher and railgun 28 each (weapons stay, so those cost nothing). Not rare: claims between
mates (the design's open question) are worth building.

## IG-54: lift shafts -- the drop down, the hook back up (with `ig_botnav`, 2026-11-30)

Billy: the bots never went for q2ctf1's railguns, down a lift off each flag room, and the hook takes a player in and
out of that room. Our bspc adds 3000 (30 s) to every drop from a plat's top into its shaft (Q2_AAS_PlatShaftDrops, as
Gladiator priced falls that hurt), so the route from a base to its railgun went the long way round, 38 s, against a
7 s run down the shaft. At map load (botlib be_ig_jump.c, libvars pushed with `ig_botnav`, read at map load):
- `ig_shaftdrop`: the 30 s comes off those drops (`ig_shaftdropprice` 1 s stays: a plat on its way up). q2ctf1: 7
  drops repriced (~5 s with the fall-damage price). Any map with func_plat.
- `ig_shafthook`: for each drop, its way back -- a grapple route from the shaft's bottom (far side) to the floor it
  left, hooked into the ceiling `ig_shafthookin` 12 units past the shaft's edge, priced at its pull
  (`ig_shafthookprice` 0.3 s + distance / `ig_shafthookspeed` 700: ~0.8 s; bspc's grapple price kept bots on the plat);
  q2ctf1: 6. Taken only when the plat is down: while it is up, or the line to the anchor is blocked, the route step is
  the ride (IG_ShaftHookBlocked; bots aimed at a ceiling behind the raised plate and stood under it, the plate
  bouncing off them: stuck kills 3 -> 26 a bench before this). With it (botlib be_ai_move.c): a plat resting at the
  bottom is the floor there, not a ride (stock Q3 put a bot on the ride whatever its route chose), but a plat that has
  started up is ridden; and a bot on the ground blocked by a plat's edge jumps onto it (a 17-unit pit at the foot of
  the red shaft held bots till the stuck kill: 8 -> 1 in a three-match bench).
- Open side first (2026-11-30, Billy on 27913: red bots stuck down there, waiting on the lift): where the shaft is
  wider than its plat (q2ctf1: red 784..831 beside a plat at 831..897, blue likewise), the hook route starts from the
  bottom's spot farthest out from the plat and is taken whatever the plat does (only a blocked line sends the bot to
  the ride). q2ctf1: 4 of the 6 routes; rail room to flag drill 82/82 red, 72/72 blue (6.3, 7.3 s).
- Kept for the map (2026-12-01, Billy on 27914: the whole blue team stuck by the railgun; a bench match had 3-4
  blue bots at the blue plat for 80 s): the hook-route check that takes out a grapple route after two pulls that
  don't land in its area (be_ig_hook.c IG_TakeOut) took the shaft hooks out in nearly every match -- a pull up the
  shaft lands as often on the plat's top beside the landing area -- and from then on the ride was the only way up,
  so bots queued at the plat. Shaft hooks are now never taken out (`ig_shaftkeep`, 1; IG_ShaftHookBlocked checks
  them each time anyway). And a hook from under the plat is dropped where one from the open part lands on the same
  floor (`ig_shaftunderplat` 0; q2ctf1: 6 routes -> 4): its start is across the plat, which rises under a bot
  walking over it -- the ride, back to its start, the plat again. 6 x 10 min with `ig_movedebug`, move lines at
  the shaft bottoms blue/red, longest stay: before 5650/1873, 795; both 1482/1225, 71; the keep alone 1768/1444, 58.
  12 x 10 min, both against neither: railgun kills 7.4 -> 12.7% (sig.), speed 283 -> 288 u/s, captures 4.4 -> 3.8
  (not sig.), stuck kills 2 and 2 (none at a shaft with them on).
- Afloat at the surface (2026-12-01, `ig_botswimsurface`, game cvar, 1, with `ig_botnav`): the bot's move was
  made into keys with the view's pitch only when its origin is in water (bl_main.c BotSwimming); afloat waist
  deep, origin just above the water, the pitch went and the down of a dive with it, so a bot that had to go
  under a lip from the surface pushed at the wall till the stuck kill (q2ctf1's middle pool, area 1344, two
  bots in 12 matches once the arm-up's detour pricing sent more bots through the water). Now a bot with
  waterlevel 2 or more swims in 3D. q2ctf1, 24 x 10 min: nothing significant on its own; stuck kills with the
  detour pricing 8 -> 3. Instagib, 25 maps x 2: level, 39 of 50 matches identical (the rest have water).
- Firing while swimming (2026-12-01, `ig_botswimfire`, game cvar, 1, with `ig_botnav`; libvar `ig_swimfire`): in
  a retreat or an item grab mid-fight, stock locks a swimming bot's view to its swim direction
  (MOVERESULT_SWIMVIEW), so it never aims and all but never fires -- bots face to face in q2ctf1's pipes not
  shooting. Measured with the libvar `ig_firelog` (`igfire` lines: thinks with a visible enemy player within 800
  units, by water/dry and AI node, and how many fired): 12 x 10 min, water retreat 3% fired, water item grab 3%,
  against 24% and 27% on dry land. Now the bot aims at an enemy in sight unless B2 holds its blaster (ai_ig_arm.c
  IG_SwimFire); at first the game also added the rest of the swim's vertical to the up key (IG_BotSwimUp, since
  removed, below). 12 x 10 min against off (off identical to the build before): water retreat 3 -> 23% fired, item grab
  3 -> 31%; frags 0.59 -> 0.66/min, carriers killed 3.3 -> 1.5/10 min, pickups captured 48 -> 72%, flag at home
  66 -> 85% (all sig.); captures 3.4 -> 3.3, fights started unarmed 22 -> 29% (sig.: a retreating bot with a
  shotgun now shoots back), speed 294 -> 288 u/s (sig.), stuck kills 3 and 3.
  24 x 10 min (seeds 13-24 added): frags 0.57 -> 0.69/min, flag pickups 7.6 -> 5.9/10 min, carriers killed
  3.5 -> 2.2/10 min, pickups captured 53 -> 66%, flag at home 65 -> 81%, carry in a standoff 50 -> 21%, returns by
  players 1.75 -> 1.12/10 min, fights started unarmed 21 -> 30% (all sig.); captures 4.1 -> 3.7 (not sig.),
  speed 295 -> 287 u/s (sig.), stuck kills 3 and 4.
  Revised the same day (Billy: make sure the red side has no issues): the red pipe (376 88 -40) collected stuck kills
  with it on -- bots swimming into the pipe rose against its lip and stayed. Two causes, both measured on seeds 49-84
  (36 x 10 min, against off): the game's up-key rest (IG_BotSwimUp) alone gave red-pipe stuck kills 1 -> 4, speed
  295 -> 288 u/s and frags 0.60 -> 0.56 (sig.) -- removed; turning to an enemy behind did it too -- now only an enemy
  within `ig_swimfireangle` (60) degrees of the swim's direction is aimed at. As shipped: water retreat 3 -> 10%
  fired, item grab 2 -> 8%, stuck kills 6 -> 2 (none in a pipe), speed 295 -> 295, frags 0.60 -> 0.62, captures
  4.03 -> 4.06, fights started unarmed 22 -> 23% (sig.).
- Water jumps that go down (2026-12-01, libvar `ig_waterjumpfix`, with `ig_botnav`; read at map load, be_ig_jump.c
  IG_WaterJumpsAtLoad): a water jump climbs out of water onto a ledge, but bspc also made some that end far below
  their start -- q2ctf1, 12: the blue pipe mouth from the pool's surface (z 144) down into the pipe (z -72) and onto
  the ledges in the mouth, 3 at the red mouth. A carrier near the surface took one, bobbed there, fell back into the
  pool and took it again (carriers stuck at the pipe's water-side entrance). Those ending more than
  `ig_waterjumpdrop` (32) units below their start are taken out (TRAVEL_INVALID); `ig_liftdebug 1` lists them.
  52 maps have some (546); in the instagib rotation only q2dm1pro (9). Found with the libvar `ig_carrylog`
  (`igcarry` lines: a flag carrier's place, AI node, enemy each think) and `ig_movedebug` now also in a retreat.
  q2ctf1, two sets of 36 x 10 min, off/on: carrier stall time (2+ s within 96 units) at the pipe mouths 23 -> 5 s
  and 17 -> 0 s; pickups captured 54 -> 63% (sig.) and 55 -> 59%; captures 3.64 -> 3.64 and 3.17 -> 3.89 (not
  sig.); stuck kills 4 -> 8 and 15 -> 11. The red pipe (376 88 -40) has stuck kills either way (3 off, 7 on over
  both sets): open. Instagib q2dm1pro (9 taken out), 36 x 5 min: level (frags 3.41 -> 3.35, speed 375 -> 376, no
  stuck kills).
- `ig_liftdebug 1`: the repriced drops (`igshaft`), the hook routes and why any were refused (`igshafthook`); 2:
  also each time a shaft hook gives way to the ride, and why (`igshaftride`).
Tried and removed: a new walk-off step from the plat's top area down (bots stalled on the plat's top area: drill 68/68
-> 7/20); a wait spot beside the plat on its open side (never reached on q2ctf1); a planner price for landing in a
shaft (no change). Measured with `ig_botarm` (IG-53): stuck kills at the shafts, 12 x 10 min: routes off 10, on 2;
captures, carries and the flag at home unchanged by them. Instagib, 25 maps x 2, on against off: frags, speed, hooks,
climbs, accuracy level, no stuck kills (16 of the maps have plats).

## IG-53: `ig_botarm` -- arm up, fight only when armed (trial, 2026-11-29; B2 of the CTF behaviour plan)

- **Requirement (Billy, 2026-11-29):** no more blaster spam; bots get strong weapons after spawning and avoid fights
  until armed; re-arm every time (a bot is nearly useless without proper guns, armour or health); unarmed bots almost
  always run; the super shotgun is strong up close and its holder wants to get close.
- **What:** game_q3/ai_ig_arm.c (libvar `ig_arm`, pushed from `ig_botarm`; off = the stock brain). Armed = a strong
  weapon with ammo: rocket launcher 5 rockets, railgun 5 slugs, chaingun 50 bullets, hyperblaster 50 cells (the BFG not since 2026-12-01),
  super shotgun 10 shells; fit = health + armour `ig_armfit` 80. A bot neither armed nor fit (not a carrier, not a
  defender of a key area) drops its long-term goal, a team task included, for the arm-up item goal
  (IG_BotChooseArmItem in botlib/be_ai_goal.c: only the items IG_ArmWant names -- a strong weapon it lacks, ammo for
  one it has, armour under 50, health under 80; guns first while unarmed -- worth their weight over the travel time,
  taken items avoided while they respawn); at most `ig_armmax` 30 s a spell, then `ig_armcool` 15 s off. Unarmed bots
  retreat from every fight (BotWantsToRetreat) and never chase; the blaster, shotgun and machinegun hold fire beyond
  `ig_armclose` 160 units (BotCheckAttack); the super shotgun's fighting distance is `ig_armssgdist` 70 (BotAttackMove;
  140 for every weapon before). Hooks: one line each in ai_dmnet.c BotLongTermGoal and ai_dmq3.c.
- **Measured (q2ctf1, 6 x 10 min, 10 bots, the CTF test settings, against B1's baseline; work/ctfbench/b2-q2ctf1):**
  time from spawn to armed 19.9 -> 9.8 s, to a heavy weapon 54.3 -> 30.7 s, lives armed 71 -> 84%, deaths before armed
  30 -> 15%, fights started unarmed 33 -> 19%, blaster shots 4.4 -> 2.6/bot/min, kills with weak guns 16 -> 2%, red
  armour 4.8 -> 14.2/10 min; CTF: pickups captured 21 -> 42%, flag at home 21 -> 39%, home flag unguarded 51 -> 28%,
  carriers killed 15.5 -> 8.0/10 min, returns 11.8 -> 4.8 (all sig.), captures 4.0 -> 6.0/10 min (n.s.); frags level;
  bot speed 324 -> 300 u/s and upper level 57 -> 47% (sig.: more item runs); hooks 11.6 -> 13.1/min. The 14 rotation
  maps x 2 (work/ctfbench/b2-maps, against b1-maps): armed 10.4 -> 5.6 s, deaths before armed 24 -> 13%, fights started
  unarmed 33 -> 21%, blaster 8.2 -> 3.1 shots/bot/min, weak-gun kills 9 -> 2%, pickups captured 20 -> 34%, flag at home
  30 -> 40%, carriers killed 30 -> 18/10 min (all sig.); captures 7.1 -> 8.3, frags, speed level.
- **The railgun as a second gun** (Billy: more railgun; `ig_armrail` 1): q2ctf1's railguns lie down a lift off each
  flag room and its rocket launchers by the flags, so arming up ended at the rocket launcher: railgun kills 0. An armed,
  fit bot without a railgun now takes one up within `ig_armraildist` 1200 units in a straight line and `ig_armrailtt`
  45 s of route (loose on purpose: the navigation prices a lift at 50 + height x 100 / speed, baked into the map's
  file -- 39 s from the blue flag to its railgun, which a drill bot runs in 8.3 s median), looked for every
  `ig_armrailwait` 4 s, at most 15 s a spell. And a bot on a plat well below its top is in the area it is really in
  (botlib BotReachabilityArea, libvar `ig_platarea`, with `ig_botnav`): it had been taken for already at the top, so a
  bot that grappled down a lift shaft onto the rising plat stood still and rode it back up (5 s of an 11 s trip).
  q2ctf1 6 x 10 min against B2 without them (work/ctfbench/b2p-q2ctf1): railgun pickups 0 -> 27/10 min, railgun kills
  0 -> 14%, super shotgun kills 51 -> 40%, flag at home 39 -> 61%, carriers killed 8.0 -> 5.5/10 min (sig.); frags,
  captures (6.0 -> 5.0), speed level. Without the plat fix frags fell 0.66 -> 0.54/min. Open: a bot that reaches the
  floor beside a raised lift can still stand there and step back on (the navigation's areas under a lift).
- **Weapon tiers, power first, no flip-flopping, own-half top-ups** (2026-11-30, Billy on 27913): two bots with
  shotguns circled each other without firing (hold-fire is now the blaster's only); everyone fought with the
  shotgun (the bots' own weapon files weight the shotguns 30-250 against the rocket launcher's 100). Armed = a power
  weapon: rocket launcher, railgun, chaingun, hyperblaster (and the BFG); the super shotgun is lower tier, so a fresh
  bot takes its base's rocket launcher (weapons stay in CTF). A bot with a power weapon and its ammo fights with the
  best of those (IG_WeapPower), except the super shotgun inside `ig_weapssgclose` 200 units; it keeps the weapon in
  hand unless the new pick weighs `ig_weapmargin` 25% more and it has held it `ig_weaphold` 1.5 s (libvar
  `ig_weapkeep`, pushed with `ig_botarm`; botlib IG_BotWeaponWeight). Fixed 2026-12-05 (`ig_weappowerforce`, 1): the
  keep rule undid the power rule -- the super shotgun's weight beats the launcher's 1.25 x out to 500 units, so a bot
  holding it kept it; now a power weapon the rule picks replaces a non-power weapon at once. q2ctf1 3 x 10 min each:
  armed bots in fights holding the super shotgun 22.5 -> 11.2% (the rest inside 200 units, by design), the rocket
  launcher 36 -> 51%, the machinegun 5.3 -> 0.5%; kills with the super shotgun 31 -> 26%, rockets 33 -> 37% (most
  shotgun kills are by bots with no power weapon: 70% of the time on 27914). A bot with only the super shotgun fights back
  inside `ig_armssgfight` 250 units. Top-ups take only items on the bot's own half (`ig_armownhalf`: nearer its own
  flag): q2ctf1's railgun rooms lie under each base, close to the middle through the walls but reached only through
  that base's flag room, and attackers went down the enemy's lift and back up, attack after attack. q2ctf1 6 x 10 min,
  all of B2 against B1 (work/ctfbench/b2s-q2ctf1): armed 19.9 -> 11.7 s, deaths before armed 30 -> 18%, kills: super
  shotgun 52 -> 19%, rocket launcher 12 -> 23%, railgun 0 -> 7%, chaingun/hyperblaster 11 -> 18%, weak guns 16 -> 3%,
  flag at home 21 -> 53%, carriers killed 15.5 -> 8.3/10 min (all sig.); frags and captures (4.0 -> 3.5) level.
  Steps on the way: the tiers alone took captures 4.8 -> 3.3 (bots with only a super shotgun ran); own-half top-ups
  took them back 3.3 -> 5.0 and frags 0.50 -> 0.67 (sig.).
- **Ammo top-ups, one railgun try a life** (2026-11-30, Billy on 27913: bots low on rockets walked past the flag room's;
  bots went down to the railgun room, came back without it, went down again): top-ups add ammo for a power weapon the
  bot is low on (rockets < 15, slugs < 10, cells < 75, bullets < 100); the railgun detour is rolled once a life
  (`ig_armrailchance` 1) and a trip back without it is not tried again that life. 27913's recording: 19 railgun trips,
  3 reached it -- bots reach the rail room floor and climb back up partway across it (open: the room's layout or a plat
  on the way; Billy to record the route). q2ctf1 6 x 10 min against the pool-exit build (work/ctfbench/w4-q2ctf1):
  frags 0.56 -> 0.64/min (sig.), captures level (4.7); railgun pickups 11.2 -> 4.3/10 min, railgun kills 10 -> 3% (sig.).
- **Top-ups** (2026-11-30, Billy: bots walked past the flag room's power shield and yellow armour when not on full
  armour; `ig_armtopup` 1, replacing the railgun-only detour): an armed, fit bot takes a railgun it lacks within
  `ig_armraildist` 1200 units, else within `ig_armtopdist` 600 the power shield it lacks, body armour under 150,
  combat under 100, jacket under 50, a megahealth under 100 health; one item a detour, every `ig_armtopwait` 4 s.
  All of them from 1200 units had teams turtling (q2ctf1: captures 5.0 -> 3.2/10 min, railgun pickups halved, power
  shield 1 -> 10.5). As built, against the railgun detour alone (work/ctfbench/b2u-q2ctf1): railgun kills 14 -> 21%,
  power shield 1.0 -> 3.2/10 min, pickups captured 48 -> 62%, flag at home 61 -> 77%, carriers killed 5.5 -> 3.2/10 min
  (sig.); captures 5.0 -> 4.8, red and yellow armour, megahealth level; frags 0.63 -> 0.57/min (sig., small). The
  report gains yellow armour and power shield rows.

- **Re-arm at the base, items that stick** (2026-11-30, Billy: every spawn re-arms -- rocket launcher, railgun and
  their ammo -- or when low on health, armour or ammo; more railgun; bots hooking toward a weapon, then going
  elsewhere). At its base the bot takes the rocket launcher first (`ig_armrldist` 800; on a fresh spawn too), then
  spare ammo for what it holds (`ig_armammodist` 800: rockets under 15, slugs under 20), then the railgun (no route-time
  limit any more, `ig_armrailtt` 0: the route down the lift was priced 38 s, IG-54), then the other top-ups; checked
  every 0.5 s while at the base. Fixes found with the re-arm drill (`ig_armdrill`, below): the arm-up state reset in
  the brain's respawn (IG_ArmRespawn: the reset sat where a dead bot never runs, so a trip a bot died on, or a
  cooldown, went on into the next life, and the railgun roll was made once a game); a finished trip empties the goal
  stack (its item goal came back as the stock item goal: bots turned back for a railgun they held); the chosen item is
  put back after a nearby-item detour (IG_ArmResume: re-choosing found it on the avoid list, a red bot by its rocket
  launcher took the chaingun); an arm trip's nearby detours stay within `ig_armnbgrange` 100 (a defender's 400 took
  bots out of the lift shaft for the health above, and back down); a placed weapon the bot holds is no item goal when
  weapons stay (botlib IG_HeldStayWeapon, libvar `ig_weaponstay` pushed with `ig_botarm`; the item file's index is not
  the inventory slot, so it maps class names to inv.h); defenders arm up too, from their own half (`ig_armdefend` 1;
  skipped before -- one bot a team is a defender and never took its base's rocket launcher). q2ctf1 12 x 10 min against
  the B2 build of 2026-11-30 morning (work/ctfbench/w6-q2ctf1, 6 matches): lives armed 81 -> 86%, deaths before armed
  20 -> 15%, railgun pickups 4.2 -> 15.4/10 min (all sig.), rocket launcher 21 -> 28; captures 5.2 -> 4.8, carry 39 ->
  41 s, flag at home 75 -> 69% (not sig.); stuck kills 4 in 12 matches. Defenders arming, on against off (12 each):
  captures 3.3 -> 4.8/10 min, railgun 8.5 -> 15.4, rocket launcher 22.9 -> 27.5 (sig.), flag at home 80 -> 69% (not).
  Gladiator, the same 12 matches (igbench `--botlib gladiator`, the q2ctf1 mesh from Billy's ctf-gladiator): captures
  0.17/10 min, kills with blaster/shotgun/machinegun 55%, railgun pickups 0, 158 u/s.
- **Top-ups from the base only** (2026-11-30, Billy on 27913: all the bots stuck): top-up and spare-ammo items within
  `ig_armrailbase` 900 of the bot's flag, not anywhere on its half -- bots in the rail room went for the cells under
  the middle pool and swam about. With the open-side hook routes (IG-54), 12 x 10 min against the build before:
  frags 0.48 -> 0.61/min (sig.), fights started unarmed 21 -> 27% (sig.), captures, railgun and flag at home level;
  stuck kills 4 -> 2.
- **The re-arm drill** (`ig_armdrill`, tool, src/ig/ig_armdrill.c): each bot from a spawn in its base (CTF puts only a
  first spawn there; the drill's respawn resets that, and switches to the blaster so its death drops nothing) until it
  holds the rocket launcher with `ig_armdrillrockets` 15 rockets and the railgun with `ig_armdrillslugs` 20 slugs
  (armed: the brain then sends it to its own flag, libvar `ig_armdrill`; top-ups limited to those items) and stands at
  its flag, or `ig_armdrilltime` 60 s; logged (`igarmdrill`), announced, respawned after `ig_armdrillpause` 2 s. A demo
  of the idea, not a target (Billy). With `ig_botpeace`, two bots: planner off ~half the runs finish (armed in ~22 s,
  back at the flag in ~31 s); planner on ~a quarter -- the slow way back up the red lift is the open item.
- Step 3 of the 2026-12-01 design (2026-12-01), each a libvar, q2ctf1, 24 x 10 min, 10 bots, against the build
  before it:
  - Detour pricing, re-arm anywhere (`ig_armdetour`, 1): a top-up is the item that adds least to the bot's way to
    its task's goal (route to the item + from it to the goal - the direct route; enemy flag for attack, get flag
    and return flag, own flag for rush base, the team goal for defend, escort, help, camp; none: the route to the
    item), within `ig_armdetourmax` (5) s, anywhere on the map (botlib IG_BotChooseArmItemDetour). It replaced the
    own-base rule and the distance limits (rocket launcher 800, ammo 800, the rest 600 and 45 s). Frags 0.47 ->
    0.57/min, rocket launcher pickups 26.8 -> 35.0 and red armour 14.0 -> 16.3 and megahealth 12.7 -> 14.7 /10 min,
    flag pickups captured 45 -> 60%, flag at home 62 -> 75% (all sig.); railgun pickups 12.3 -> 10.0 (sig.: the
    rocket launcher comes first now from anywhere); captures 3.6 -> 4.4 (not sig.). It sent more bots through the
    water: stuck kills 3 -> 8 till the surface-swim fix (IG-54, `ig_botswimsurface`), with it 3.
  - The ready rule (`ig_armready`, 0 -- off): an attacker leaves only with health 90 and armour 25. Captures 4.3
    -> 3.4 /10 min, frags 0.57 -> 0.49 (sig.), speed 295 -> 291 u/s (sig.), flag at home 65 -> 76%: turtling.
  - The railgun optional (`ig_armrailopt`, 0 -- off): priced by detour, `ig_armrailattack` (5) s,
    `ig_armraildefend` (15) s for a defender, instead of a trip from the base every life. Railgun pickups 9.7 ->
    6.9 /10 min (sig.), stuck kills 3 -> 14 (trips from mid-map took the pipes). Waits on the pipe routes.
- The BFG out, armour first (2026-12-01, Billy on 27913: the BFG as a power weapon kept the bots in the water, and
  they took cells and the hyperblaster before the body armour in it): the BFG no longer arms a bot, nor is it or
  cells for it wanted on an arm-up (a bot that holds one still fights with it); for an unarmed bot body and combat
  armour (1.0, 0.95) now come before the hyperblaster (0.9) and cells (0.7) -- they were halved. 6 x 10 min: time
  swimming 21.9 -> 12.6%; arm-up targets BFG 7138 status lines -> none, body armour 3309 -> 6796, cells 2392 -> 917.
  12 x 10 min against the build before: fights started unarmed 27.7 -> 19.6% (sig.), speed 288 -> 297 u/s (sig.),
  suicides 0.05 -> 0.03/min (sig.), time to armed 10.8 -> 12.5 s (sig.), frags 0.66 -> 0.46/min (sig.: BFG kills
  63 -> 4), rocket launcher pickups 31.6 -> 24.7 and railgun 14.6 -> 11.7 /10 min (sig.), kills with the super
  shotgun 14 -> 25% and chaingun/hyperblaster 10 -> 18% (sig.), captures 3.8 -> 4.1 (not sig.).
- Claims between mates (2026-12-01, libvar `ig_armclaim`, pushed with `ig_botarm`): an arm item a teammate's errand is
  on its way to is left to it, unless this bot gets there `ig_armclaimlead` (1) s sooner (ai_ig_arm.c IG_ArmClaimed;
  the mate's claim read from its memory's errand). And a fresh spawn whose base rocket launcher a mate has claimed
  goes for the railgun instead, the rockets after (`ig_armclaimrail`, 1; Billy's idea: the two power weapons split).
  Races counted with `ig_armgoallog` + `ig_chasebrain 2`, tools/igbrainstat.py --races. q2ctf1, 24 x 10 min:
  claims alone against none -- races 18 -> 6% of arm-item picks, time to armed 13.6 -> 12.7 s, rocket launcher
  pickups 31 -> 39 /10 min, fights started unarmed 25 -> 23%, speed 294 -> 301 u/s (all sig.), captures 3.8 -> 3.4
  (not sig.). The railgun instead, against claims alone: railgun re-arm picks 69 -> 152, railgun pickups 9.2 -> 11.6
  /10 min and kills with it 5.9 -> 9.2% (sig.), captures 3.4 -> 4.1 (not sig.). Both against none: time to armed
  -0.9 s, rocket launcher +16%, railgun +34%, speed +4 u/s (sig.), captures 3.8 -> 4.1, flag at home 72 -> 67% (not
  sig.); stuck kills 3, 2, 4.

## IG-52: `ig_captimes` -- capture times and the fastest-capture table (trial, 2026-11-29)

- **What** (Billy: his route timing on each capture; a leaderboard per map that survives restarts): src/ig/ig_captime.c.
  The capture message gains the carry's time from the carrier's own pickup ("Greed captured the BLUE flag! (1m20.3s)").
  A run from the flag stand (not a dropped flag picked up again) enters the map's table: the ten fastest players and
  the one fastest bot. Written at once to `captimes/<port>/<map>` under the game's write root (one line per entry:
  tenths, name, date, bot), so a restart, a crash or a map changed by vote loses nothing -- unlike OSP's high-score
  table, which is written only when a level ends on its own.
- **Shown:** a line under the capture message on a new fastest time (players: the record; otherwise the rank, to the
  player); `captimes` in the console, any time (Threewave's team play has no OSP menu); a "Fastest Captures" entry in
  Threewave's observer menu, under Chase Camera (a menu page with all ten and the best bot, open until the player
  returns or closes it); the top three and the best bot at the level's end.
- **Teleports:** a carry teleported by a drill or by the stuck/lava rescue is timed but not tabled (a drill put
  a 0.4 s bot time on q2ctf1, 2026-11-29).
- **Hooks:** g_ctf.c's capture message and flag pickup, g_cmds.c's command chain, p_hud.c's BeginIntermission, the
  joinmenu row. Reset in the fork's server.cfg; on only on 27914's launch until approved.

## IG-51: CTF movement on q2ctf1 -- water, ladders, drops (trial, 2026-11-29)

All in the brain's planner and simulator (game_q3/ai_ig_plan.c, ai_ig_pmove.c), on top of the existing
navigation files; nothing per map. Measured on q2ctf1 (the CTF benchmark map), 10 bots, 10 min matches.

- **The LMCTF grapple for bots in CTF** (the CTF plan's hook step): Threewave's offhand grapple styled by `hook_type lmctf`;
  14 maps x 4 against the planner alone: hooks 5.6/min, slingshots 3.9/bot/min, over 400 u/s 14.5 -> 16.7% (sig.),
  captures 5.7 -> 6.1 (n.s.).
- **Swimming in the simulator:** Q2PRO's water level, water friction, swimming along the full view at half speed and
  the jump out of water; the hook pulls through water damped by its friction.
- **Water and ladders** (`ig_planwater` 1): in water, and where the route swims, water-jumps or climbs a ladder, the
  planner weighs hooks aimed along the route (its points, the goal, a ladder's top raised a body height) against the
  stock swim or climb priced by its route time (`ig_planwatermargin` 0.3). 3 x 10 min: hooks started in water
  1 -> 203, armour trips hooked on the way out 0/29 -> 12/15, frozen ladder thinks 119 -> 20 per match.
  Billy's flag-to-flag water run (work/billy-ctf1-water-route-2026-11-29.log, 20.1 s) as a drill: bots ~23 s median,
  best 19.7 (25.8 without); the underwater leg 12.0 s against his 13.1.
- **No hanging on ladders** (`ig_ladder`): a bot on a ladder with no climbing input keeps climbing the way it went,
  and reverses after `ig_ladderflip` 1 s blocked (a bot above, usually): frozen ladder thinks 334 -> 119 per match.
- **The stuck watchdog in CTF** (IG-30, game side): a stuck bot dies as by `kill` instead of being moved to a spawn
  point, so a carried flag drops where it was stuck. Temporary (Billy): until bots free themselves.
- **A stuck hook let go:** our hook pulling while the bot is still for `ig_planhookstuck` 0.6 s is let go (Slash hung
  6 minutes at the red pipe mouth; the stuck watchdog spares a hooked bot).
- **Fall damage priced** (`ig_planfall` 1): the simulator takes P_FallingDamage on every landing (water and CTF's
  grapple exemption -- hooked, or within two frames of the let-go -- included; game libvars `ig_falldamage`,
  `ig_hookfallsafe`); `ig_planfallhp` 0.05 s a point, x1-x4 as health falls, x2 carrying a flag, a deadly fall
  `ig_planfalldeath` 20 s. The game logs each hit as `igfall` with `ig_moverec`.
- **Far-target hooks** (`ig_planfar`, off by default): aimed at the route's far points and the goal, 8/20/35 up
  (Billy's 34-degree hook toward the red flag). Alone they took carriers 338 -> 352 u/s but fall damage
  1.2 -> 3.9 hp/min; with fall pricing the damage is level (9 x 10 min). Off until approved.
- **Grapple-downs** (`ig_plandrop` 1; Billy's three on q2ctf1, work/billy-ctf1-grapple-down-2026-11-29.log): at a
  walk-off or jump down of `ig_plandropmin` 150+ units, or falling where the simulated fall lands that far below, the
  planner always takes a hook if one works (`ig_plandropalways`): slingshots to a wall ahead, or a hook at the floor
  below held through the landing (with a jump-first version), worth `ig_plandropbonus` 0.2 s for its controlled
  landing; one drop in `ig_plandropceilchance` 0.2 the bot fancies the ceiling over the drop. At a drop, and in the air
  after its hook, a hook reaches only as far as it flies in `ig_planhookmaxfly` 0.6 s (480 units for LMCTF; OSP
  unchanged): LMCTF's slow hook took 0.9 s to walls 700 out. Not at speed: a bot over `ig_plandropspeed` 400 u/s flies
  the drop. Drills (one bot, each spot ~90 runs): spot 2 (the rockets-and-cells ledge) hooked 11 -> 88%, landed
  hooked 6 -> 75%; spot 3 (the red ladder shaft) 0 -> 100%; spot 1 (the flag-room drop) 0 -> 100%, but 0.9 -> 1.8 s.
  Matches (q2ctf1, 9 x 10 min, far hooks on both sides): grapple-downs on vs off -- fall damage 1.47 -> 1.26 hp/min,
  hooks 8.0 -> 11.0/min, carrier speed 344 -> 326 u/s, pickups captured 27 -> 19% (all sig.), captures 4.8 -> 3.6
  (n.s.). The cut before the ceiling roll and the follow-up rules had fall damage 0.64 and captures level (4.7):
  the occasional ceiling hook is a style that costs time and damage in matches. Open: the flag runs' loss.
- **Since** (2026-11-29, same day): the always-hook rule only where the plain drop hurts (`ig_plandropalwayshurt` 1:
  spot 1, beside the red flag, went 1.8 s back to 0.9); a pinned CTF grapple let go game-side when the bot covers under
  48 units in 1.5 s while pulling (bots dragged along the floor below the walkways for up to 3 minutes; IG_BotHookPinned);
  item detours in water with the hook x `ig_nbgwatermul` 2.5 (q2ctf1 9 x 10 min: red armour visits 43 -> 73). q2ctf1
  9 x 10 min against grapple-downs off: fall damage 1.47 -> 1.12 hp/min (sig.), carriers 344 -> 342 u/s, all bots 320 ->
  318 (level), captures 4.8 -> 4.4 and pickups captured 27 -> 23% (n.s.), hooks 8.0 -> 10.7/min (sig.). Instagib, 28
  maps x 2 x 5 min, the new movement on vs off: frags 4.32 -> 4.37/min, rail accuracy 25.1 -> 25.2%, 341 -> 345 u/s
  (all level); hooks 12.5 -> 13.9/min and slingshots 6.6 -> 8.0/bot/min (sig.).
- **Round-trip drill** (q2ctf1, blue bot): blue flag -> blue shaft -> water -> red shaft -> red flag and back,
  `ig_paddrillviarange 64` so the flag is touched: 13 of 19 runs back in 90 s, median 50.1 s, 7 captures; with the
  pinned-grapple let-go 24 of 24, median 48.7 s, 14 captures.
- **Tried, removed:** straight-up/down shaft anchors at ladders (no gain in the drill); a reach cap on every LMCTF
  hook (all bots 320 -> 287 u/s); a grapple-down bonus of 0 or 0.4 (0.2 was best).
- **Billy's timed water carry** (2026-11-29, work/billy-ctf1-routes-timed-2026-11-29.log: blue flag to red base through
  the water, 18.6 s; he is on the hook most of the way under water). As a drill (6 x 5 min, ~75 runs a side), old ->
  new: median 24.9 -> 22.8 s, best 21.3 -> 18.9 s. What changed:
  - `ig_planwaterfan` 1: under water, hooks fanned round the way ahead (the next three route points, 30 degrees round
    each, straight up once; any wall 150+ out; up to `ig_planwaterfanmax` 14 anchors): inside a pipe the route's own
    points are seldom in sight, so only the stock swim was left. 25.7 -> 24.3 s alone.
  - `ig_planladderpen` 1 s: with a hook, a route that climbs or descends a ladder within `ig_planladderdist2` 400
    units costs that much more (the navigation prices q2ctf1's exit shaft at 1.5 s; the stock climb took 3+). The
    shaft out of the water, bottom to top: 2.7 -> 1.9 s median (Billy 1.1).
  - `ig_planstockpen` 1 s: by a ladder, out of water, the stock move is priced that much over its route time (the shaft
    rim to the water: priced 0.7 s, taken 1.6).
  - `ig_planladderdrop` 1 / `ig_planladderair` 1: off the rim of a drop beside a ladder, falling or airborne on the
    route's way down, the drop's logic rather than the stock ladder descent (it took the bot for on the ladder, backed it
    up and pressed jump, back onto the rim).
  - `ig_plandropdownonly` 1: the always-hook rule at a drop takes only hooks whose simulation ends at least
    `ig_plandropmin`/2 below (it had picked a slingshot back the way the bot came).
  - Debug `ig_plandebug 7`: every option with its flown time, the route time from its end, its penalties and its end.
  Still behind Billy: the rim of the shaft down (1.6 s to drop in, Billy 0.7: a narrow shaft the bot overshoots at a
  run; he hooks straight down off the edge), the pipe (7.1 s, Billy 5.6) and the shallow corridor. Other routes:
  main and fast main level (dry); mixed median 35.3 -> 36.0, best 33.1 -> 29.1 -- its way out of the flooded room is a
  navigation choice (the bot leaves by the west side, Billy hooks up the east). q2ctf1 6 x 10 min, 10 bots: all level
  (carry to capture 67 -> 44 s n.s.), hooks 10.6 -> 11.6/min (sig.); instagib 28 maps: level.
  Tried, removed: a reach cap on hooks under water (400: 24.5 s, 600: 23.8; Billy's bite in 0.2-0.4 s, but the bot's
  long pulls pay); on the rim itself the drop's hooks (they pull into the lip: rim 2.2-2.7 s), the planner's own run off
  it, a straight run at the reach's end, and the drop test trusting the route (2.7 s).
- **Turn hooks** (`ig_planturn` 1, Billy's suggestion 2026-11-29; his fast main carry): anchors on the exit line of
  the route's next turn of `ig_planturnmin` 35+ degrees 100-700 units on -- points 250/500/800 units along the exit, at
  the floor and at eye height, kept only where the hook bites 150+ units past the corner -- priced x `ig_planturnmul`
  0.5; no controller, the simulation judges them (the corner turn hook removed in ig-0.5 was one). Flag to base with no
  waypoints (4 x 5 min, ~48 runs a side): 25.2 -> 24.6 s median, best 22.8 -> 22.4 (Billy's main 24.8, fast main 21.2);
  out of the blue flag room 3.6 -> 1.9 s. q2ctf1 6 x 10 min: all bots 315 -> 324 u/s (sig.), carriers 333 -> 347 (n.s.),
  hooks level. Instagib 28 maps x 2: frags, speed level; hooks 14.0 -> 15.2/min (sig.) -- the open item of hooking
  more than Billy. Note for drills: a waypoint is the planner's goal, so it plans to arrive there, not to pass at
  speed (Billy enters the blue corridor at 800 u/s on one pull; the waypointed bot at 300).
- **No walking bots** (2026-11-29, Billy: the trait does not belong in this mod): Q3's walker trait (Crash alone of the
  44 characters, 1.0) sets MFL_WALK, so every stock move went at 200 u/s -- on 27914's drill Crash averaged 283 u/s
  against 430 for the filler bot, runs 32-37 s against ~25. Crash's character file now has it at 0 (data, every mode);
  the server repo's deploy.sh now installs the brain's botfiles, which no step did before.
- **Drill** (IG-43's `ig_paddrill`): `ig_paddrillvia` takes several waypoints (`x_y_z+x_y_z`), `ig_paddrilltime`
  the time limit, `ig_paddrilldebug 1` prints the routing from where the bot is.
- **Carrier log** (`ig_ctfdebug 1`, tool, 2026-11-29): an `igcarry` line a second per flag carrier (team, flag, long-term
  goal, the rush's away time, both flags, position). First read (IG-50's CTF analysis notes): 86% of carrying is in a standoff
  (the bot's own flag taken too), where the stock rule's 5-15 s "walk near the base" sends carriers back out.
- **Out of the pool over the rim** (2026-11-30; Billy: out through the top, not the teleporter or the pipes; his six
  q2ctf1 exits, work/billy-ctf1-water-exits-2026-11-30.log: swim up to the surface, look 45-75 up, hook the rim or the
  wall above, pulled out at 500-650 u/s, down on the courtyard 1.0-1.5 s after the fire). `ig_planwaterexit` 1: within
  `ig_planwaterexitdepth` 48 units of the surface, hooks at 8 headings and 40/55/70 up that bite above the surface on
  dry walls, judged by the simulation against the swim (the navigation has no step out over the pool's high rim).
  `ig_planwaterrise` 1: deeper, with the goal 100+ units above the surface, 64 units of air over it and the swim longer
  than `ig_planwaterriseswim` 3 s, the bot swims straight up first. (Rim hooks from any depth, tried first: no change.)
  Billy's exits as drills (start where he went in, goal where he landed; bots median before -> after, Billy): middle a
  7.2 -> 1.4 s (1.5), middle b 5.2 -> 3.3 (1.7 from his hook), out 1 3.6 -> 2.0 (1.1), out 3 9.4 -> 9.1 (3.7), out 4
  2.1 -> 3.4 (2.3). Full games (q2ctf1 3 x 10 min, every visit to the middle pool): out over the rim 18 -> 38%, through a
  pipe or the teleporter 42 -> 35% (the rest leave by another pipe; many visits are for the red armour on the bottom).
  q2ctf1 6 x 10 min against B2 (work/ctfbench/w2-q2ctf1): pickups captured 35 -> 59%, carriers killed 8.3 -> 3.5/10 min
  (sig.), captures 3.5 -> 4.7 (n.s.); frags 0.67 -> 0.56/min (sig.). Diagnostic `ig_plandebug 8`: an `igrise` line.
- **Weapon switch log** (`ig_weaplog 1`, tool): an `igweap` line per switch -- q2ctf1: 14 switches per bot-minute,
  half back within 3 s (listed for later: the CTF plan's weapons step).

## IG-50: the CTF benchmark (tool, 2026-11-29)

- **What:** src/ig/ig_ctfstats.c counts CTF inside the `sv igstats` window (CTF rules only, nothing written to the
  game): `igctf <frame> take|repickup|capture|return|lost|autoreturn <client> team <t> flag <f> [carry <frames> dist
  <units>]` from one-line `// IG:` hooks at Threewave's five flag events (src/ctf/g_ctf.c); at `sv igstats`, an
  `igctf summary` (frames each flag was home, home and unguarded -- no living teammate within 800 --, carried,
  dropped; captures) and `igctf client` lines (takes, caps, returns, lost, carry frames and distance, frames a
  teammate / an enemy was within 512 of it carrying, frames it was near its own carrier). tools/igbench.py: `--cfg`
  takes a file path (the server repo's ctf.cfg is copied in), the harness also zeroes `minimumplayers` and
  `capturelimit`, and the report gains CTF rows (left out where a mode has no such data).
- **Baseline** (2026-11-29, stock movement -- ctf.cfg: planner and map knowledge off, no hook; 14 maps x 4 seeds,
  10 bots, skill 3, 10 min; work/ctfbench/baseline-2026-11-29.md): captures 5.3/10 min (every map has some), 17% of
  flag pickups end in a capture, carriers killed 31.5/10 min, carry to a capture 39 s (q2ctf6 95 s), carrier speed
  250 u/s (instagib bots 339, Billy ~417), a flag at home 31% of the time and unguarded 40% of that, a teammate
  within 512 of the carrier 53% of the carry.
- **Fall damage** (2026-11-29): `igstats client` lines carry `falldmg` and `falls` (falling damage taken in the
  window, falls that hurt; IG_StatsFall at P_FallingDamage), reported as fall damage/min and hurting falls/min.
- **Planner and map knowledge in CTF** (the CTF plan's planner step, same 56 matches, work/ctfbench/planner-2026-11-29.md):
  carrier speed 250 -> 294 u/s, all bots 247 -> 281 u/s, time over 400 u/s 0.8 -> 14.5% (all sig.); fall damage
  1.0 -> 2.5 hp/min, hurting falls 0.21 -> 0.44/min (sig., small); captures 5.2 -> 5.5/10 min, pickups captured
  17.0 -> 17.7%, frags and deaths level (n.s.). Faster carriers alone do not capture more: they die as often.
- **B1, the behaviour baseline** (2026-11-29, the CTF plan's first behaviour step): src/ig/ig_fightstats.c, any mode,
  only in the igstats window, one-line `// IG:` hooks at PlayerNoise's weapon noise (shots), T_Damage (a fight starts
  at the first damage either way after 3 s of none), ClientObituary (kills, by the killer's held weapon) and
  Touch_Item (pickups by team; health boxes told apart by their classname). `igfight client` lines: spawns, lives
  armed and the frames to it, the same for a heavy weapon, deaths, deaths before armed, fights, fights started unarmed;
  `igfight weapon` lines: shots, kills, fights started per weapon; `igfight item` lines. Armed (Billy): the rocket
  launcher (5 rockets), railgun (5 slugs), chaingun (50 bullets), hyperblaster or BFG (50 cells), super shotgun (10
  shells); heavy = the same without the super shotgun. ig_ctfstats.c adds per carrier the standoff frames, where
  carriers die (own base, between, enemy base: 600 units of a stand), whether in a standoff, and health + armour
  2 s before death. The report's new rows: time to armed / heavy, lives armed %, deaths before armed %, fights started
  unarmed / with the blaster %, blaster shots, kills by weapon, pickups of red armour, quad, mega, rocket launcher,
  railgun; the CTF carrier rows. Baseline (q2ctf1 6 x 10 min, 10 bots, the CTF test settings;
  work/ctfbench/b1-q2ctf1): armed 19.9 s after a spawn (heavy 54.3), 71% of lives armed, 30% of deaths before armed,
  33% of fights started unarmed (10% with the blaster), blaster 4.4 shots/bot/min; kills: super shotgun 52%, rocket
  launcher 12%, chaingun/hyperblaster 11%, weak guns 16%, railgun 0 (railgun picked up 0.17/10 min); red armour
  4.8/10 min, quad 3.0; carriers: 84% of carrying in a standoff, 78% killed in one, killed between bases 52% / at their
  own base 46%, health + armour 60 two seconds before death; captures 4.0/10 min, flag home 21%, unguarded 51% of that.
  The 14 rotation maps x 2 (work/ctfbench/b1-maps): armed 10.4 s (heavy 15.3), 76% of lives armed, 24% of deaths
  before armed, 33% of fights started unarmed (18% with the blaster), blaster 8.2 shots/bot/min; kills: rocket
  launcher 24%, super shotgun 23%, railgun 22%, chaingun/hyperblaster 16%, weak guns 9%; red armour 7.1/10 min, quad
  4.9; carriers 75% in a standoff, 78% killed in one, health + armour 63 two seconds before death; captures 7.1/10 min.
  (Megahealth read 0 in both baselines: every health box is the one item "Health"; counted by the box's classname since:
  q2ctf1 then shows 16 megas in 10 min.)
- **CTF analysis notes** (moved here from the retired CTF-PLAN.md, 2026-11-29; the plan itself is the CTF Bot Ideas
  doc, claude.ai/artifact/GAyEwH6xfnwveZpchdRd1N):
  - Recordings: work/ctfbench/rec-q2ctf1 (12 x 10 min, all bots) and `trouble.py <map> <log|dir>` (every trouble
    spot named by the nearest item). Bots walking out and back is ~11% of bot time, mostly normal goal behaviour
    (item detours, following an escorted teammate, flag events); real route reversals ~7% of it. Role flip-flops are
    rare (A->B->A 0.07/bot-min; on a flag take 10% of the team turn to return it).
  - Carrier data: brain libvar `ig_ctfdebug 1` (`igcarry` lines) read by work/ctfbench/carry.py (`S=<bench dir's
    parent> carry.py <bench dir name>`). q2ctf1 6 x 10 min: 120 carries, 28 captured; 86% of carrying in the
    standoff (own flag taken too), where the stock Q3 rule's 5-15 s "walk near the base" (rushbaseaway_time) drops
    the base goal; 78 of 92 carrier deaths then.
  - One recorded 27913 match: work/ctf-27913-q2ctf1-match-2026-11-29.log (ig_moverec 2 + ig_movedebug 1, 15 min,
    3-3), read by work/ctfbench/match.py (carries, escorts, defense near the stand, kill weapons, items by touch):
    own flag home 15/24%, stand guarded 36/32% of that, kills ~84 (super shotgun 65, rockets and railgun 0).
  - Items on ledges (parked): q2ctf1's ledge rockets and cells, 0 visits in every bench, though a bot sent there
    climbs it 91/91 in ~1.2 s. Bots take items only as detours of up to 1.5 s (BotNearbyGoal range 150); the route
    prices a climb at `ig_bothook_cost` 1.5 s + distance (2.65 s there, twice real); as a long-term goal it loses to
    the floor rockets nearer the flag; `ig_bothook_cost 50` alone gave 0 visits. Fix: climbs priced by flight + pull,
    a detour allowance for items a hook away; climb prices are shared with instagib.
  - The quad on the way in: q2ctf1's quad (112 856 272); Billy's quad runs went quad -> enemy flag in 16.2 s (water) and
    17.1 s (main), the drill bots 17.9 and 15.9 s -- only the choice is missing.
  - Weapon flip-flopping: q2ctf1 2 x 10 min, 14 switches per bot-minute, half back within 3 s (shotgun <-> super
    shotgun, the rocket launcher too); BotChooseWeapon (ai_dmq3.c) re-picks every think from fw_weap.c's distance-
    stepped weights, no hysteresis. Log: `ig_weaplog 1`.

## IG-48: `ig_botplanclimb` -- climbs as planner moves, fired on the run (folded into `ig_botplan`)

- **Requirement:** `ig_botplanclimb 1` with `ig_botplan` and the bots' hook (libvar `ig_planclimb`; not with
  LMCTF's hook unless `ig_planclimblmctf`). IGX_FindClimb: a TRAVEL_GRAPPLEHOOK route within `ig_planclimbdist`
  600 units along the route is the planner's -- its anchors (bspc's, and the climb table's frame and landing floor,
  IG-36: IG_ClimbAnchorList) become slingshot targets (class `climb`, priced `ig_planclimbmul` 0.2), simulated from
  where the bot is, moving, with the hook's own flight time (a slow hook fires earlier) and pull; the climb step is
  not a stop for the sim; while hooked, replanning decides the let-go. The stock grapple travel stands down while the
  planner notes the climb (IG_PlanClimbOwns); after `ig_planclimbgive` 3 s on one climb without firing, it is the
  stock's again.
- **Why:** Billy (2026-11-27): bots stop dead, then hook and get pulled, where a seasoned player keeps moving toward the anchor; with a slow hook he prefires. The stock travel walks
  to the route's start, stops and aims (71% of climbs from a standstill); loosening it lost climbs (IG-32 note).
- **Measured:** q2rdm11, q2dm1, q2rdm4, q2dm1pro x 4 fighting, OSP: climbs 516 -> 730 (649 the planner's), fired
  from a standstill 71 -> 15%, speed at the fire 0 -> 285 u/s, landing up top 54 -> 53% (~280 -> ~390 climbs).
  28 maps x 4: all level, slingshots/bot/min +0.9 (the climbs). LMCTF's hook, 28 maps: hooks that climbed 38.9 ->
  36.2% (significant), so off with it for now.
- **LMCTF (2026-11-28, on):** the outcome check showed LMCTF predictions as good as OSP's (climbs 12 units off at
  0.5 s, OSP 9), so the loss was elsewhere: 16% of the planner's LMCTF climbs never bit (OSP 5%) -- its hook flies at
  800 u/s and the 0.4 s hook commit let go of it mid-flight. The commit now lasts until the hook should have reached
  its anchor (distance / `ig_hookfly` + `ig_planhookcommitpad` 0.15 s, at least `ig_planhookcommit`, at most 2 s).
  4 maps x 4: never bit 16 -> 11% (OSP 5 -> 3%); the planner's LMCTF climbs fired standing 6% (stock 75%). 28 maps
  x 4, LMCTF with planner climbs vs ig-0.5: level (frags 4.44/4.39, 305/308 u/s, upper 26.5/25.9%), slingshots
  1.94 -> 2.50/bot/min (sig.); "hooks that climbed %" 38.7/37.6 is a share of more hooks (climbs per minute the
  same). OSP with the commit: level. Left: 12% of the planner's LMCTF climbs let go rising and fall back (OSP 9%);
  at 1 s the planner expects them 34 units higher than they get. Climbs landing are slower with LMCTF: median
  4.8 s stock, 3.2 s the planner's, against OSP's 4.1/3.2.
- **Climbs through a fight's start (2026-11-28, libvar `ig_planfightclimb` 1):** tagging every place the brain lets
  go of the hook showed 71-73% of the climbs let go earlier than planned (both hooks) were IGX_FightFlight: a fight
  starting mid-flight dropped the planner's hook whenever that was safe -- right for a slingshot, but a climb fell
  back. Now a climb goes on: the fight node runs the planner toward the goal it was climbing to (kept 5 s), which
  lets go when its simulation says so. 4 maps x 4: planner climbs landing (8 s) LMCTF 58 -> 70%, OSP 75 -> 85%;
  LMCTF never bit 11 -> 3%. Climb height bias at 1.0 s: LMCTF +32 -> +16, OSP +24 -> 0 (position off 69/65 ->
  39/37). 28 maps x 4: level; hooks that climbed LMCTF 37.6 -> 38.9%, OSP 39.8 -> 41.5% (sig.), upper +1 pt.
- **Stall fix (2026-11-27):** Billy saw a bot (Grunt) sit in the twin-pad room before falling back to a stop-and-hook
  climb: the stock travel stood down whenever the planner had seen the climb, also on thinks the planner did not move
  the bot, and the give-up clock restarted when the route flipped between two climbs. Now the planner owns a climb
  only on a think it moves the bot, and one give-up stretch covers every climb inside it. 4 maps x 4: stalls (1.5 s+
  standing) 79 -> 34 (stock 43), fired from a standstill 26% (stock 71%), climbs landing up top unchanged at 53%.

## IG-47: `ig_botfastjumps` -- momentum jumps and the lip slingshot (folded into `ig_botnav`)

- **Requirement:** `ig_botfastjumps 1` with `ig_botnav` (libvar `ig_fastjumps`, read at map load;
  botlib/be_ig_jump.c, the planner in game_q3/ai_ig_plan.c). At load the gap scan also takes gaps a run
  cannot clear but speed can: up to `ig_fastjumpmax` 420 across and `ig_fastjumpdrop` 160 down, take-off
  points along long areas, the slowest take-off speed that lands found by simulation (up to
  `ig_fastjumpneed` 450), priced at the flight at 500 u/s + `ig_fastjumpprice` 0.1 s; and the same jump
  from the area the straight run-up starts in (bspc joins thin floor strips through their middles). These
  are TRAVEL_STRAFEJUMP routes, offered to a bot moving `ig_fastjumpon` 500 u/s (kept down to
  `ig_fastjumpoff` 380); the planner plans with them from `ig_fastjumpplan` 250 u/s, aims at the landing
  and sees it from `ig_planlookjump` 1200 units, and its simulation proves the jump or rules it out. The
  take-off keeps the speed (no run-up back-off). Before a momentum jump, Billy's lip slingshot
  (BOT-TRICKS T27, `ig_fastjumplip`): steep floor anchors (20-32 down) and low ceiling anchors (10-18 up)
  short of the edge, and a hook held past the edge costs `ig_fastjumphookacross` 1 s per 50 ms.
  Debug: `ig_fastjumplog`, `ig_gapjumpdebug`, `ig_plandebug 2` (igfj, iglook).
- **Why:** Billy (2026-11-26): bots should bots should use their momentum to jump the gap (q2rdm11's walkway end)
  and find such spots on every map; then (2026-11-27) a slingshot should make the momentum, not a pull
  straight across to the far wall ("predictable"); his recording
  `work/hook-live/billy-ztn2dm3-lip-slings-2026-11-27.log`.
- **Measured:** found on 27 of 28 maps (0-74). q2rdm11 pad-line drill: walkway-end gap jumped 46 -> 86%
  of tries. ztn2dm3 spawn drill (the ledge by the mega health): planning only from 500 u/s the slingshot set
  a heading into the column (91% hit it); planning from 250: 0% hits, 89% clean; with the lip slingshot:
  lip slingshots 0.2 -> 0.88/try, far-wall pulls 1.5 -> 0.24/try, 77% clean, median 1.4 s. 28 maps x 4
  fighting: level, no map significant; taken 0.02/bot-min in fights (bots seldom meet one fast) -- speed-aware
  routing (IG-46 route momentum, IG-49 measured link times) tried for it: no gain, both removed. No grapple (28 maps): no change.
- **Lip slingshot along the route (2026-11-28):** on ztn2dm3 the lip hook should line the bot up with the doorway at the end of the line, carrying it over the gap
  into the next room; in general it should get the bot along its route faster (Billy's direction). Before a momentum
  jump the planner proposes lip slingshots (his steep floor hooks 20-32 down, low ceiling hooks 10-18 up, short of the
  edge) along the route's farthest straight point past the landing (IGX_RouteOn); the yaw fan stays as the fallback. (Aimed
  at the lip's very edge the hook grazed past: 134 of 189 fired at nothing.) ztn2dm3 spawn drill (goal: the landing):
  lip floor slingshots 92 -> 241 of the bot's hooks, far-wall pulls 22 -> 3, spawn to landing 1.30 -> 1.20 s; from the
  spawn the line to the far doorway crosses the ledge's edge at x -519 (Billy, who first moves west along the ledge,
  -585..-618). Note: with the goal in the doorway room the route takes the stairs (no faster at a run) -- speed-aware
  routing again. 28 maps x 4 with IG-47 and IG-48 on: all level, slingshots/bot/min +0.7.
  Then Billy: landings should be further right, centred on the doorway. The landings (median x -805,
  the doorway's centre -976) came from the drill's goal -- the jump's own landing, east of the doorway's line. With the
  goal in front of the doorway (-976 330) the route-line lip slingshot lands centred on its own: median x -1007, 52% in
  line with the opening, 2.70 s from the spawn. A doorway search with steering to a landing on the doorway's axis
  (`ig_fastjumpdoor`, `ig_fastjumpdoorsteer`) added nothing there (57%, 2.75 s, more missed hooks): removed 2026-11-28.
- **Billy's lip slingshot, measured (2026-11-28, `work/hook-live/billy-ztn2dm3-gap-and-stairs-2026-11-28.log`):** his
  fastest runs (start to doorway 1.34-1.58 s, against 1.92-2.05 down the stairs): running west along the ledge he
  fires in the air at ~350 u/s, 17.6 deg down at the lip ~220 units ahead, holds 1 frame, lets go 130 short of the
  anchor at 943 u/s, and the line carries him over the gap and through the doorway. The bots let go of 40% of their
  lip hooks before the bite (replanning while the hook flew). Now: lip anchors from 14 deg down, a one-think let-go
  option for lip anchors, and a fired hook of ours is held until it bites (`ig_planhookcommit` 0.4 s; every hook,
  not only the lip's, unless every hold is bad). ztn2dm3 drill: hooks that hit nothing 66 -> 26, lip floor
  slingshots 91 -> 151, best from x -330 to the doorway 2.45 -> 1.15 s (Billy 1.03); let-go ~800 u/s (Billy 943).
  28 maps x 4: +5.2 u/s (significant, the commit), the rest level. Variety (Billy: about half lip slingshots, half strafe jumps down the stairs): every `ig_fastjumproll` 8 s a bot rolls whether it takes momentum jumps, at
  `ig_fastjumpchance` 0.5 -- the drill 59% jump / 40% stairs (stairs 2.05 s, Billy 1.95).

## IG-44: `ig_botroamgoal` -- a fair random roam goal (off)

- **Requirement:** `ig_botroamgoal 1` (libvar `ig_roamgoal`). With no item to fetch (instagib:
  always) and no hunt trace (IG-7), BotChooseLTGItem falls back to AAS_RandomGoalArea; with the
  switch on, a one-line hook there calls IG_RandomGoalArea (botlib/be_ig_roamgoal.c) instead. Once
  per map it lists the floor areas -- reachable, ground face over 300, the trace down from the centre
  lands in the area, no water, lava, slime or do-not-enter -- each weighted by its floor size, so a
  goal is a uniform spot on the map's floor. Each call picks among those reachable from the bot,
  at least 256 units away, with a travel time (8 tries). AAS_MarkReachableAreas lost its `static`
  for it. Debug: libvar `ig_roamgoaldebug` prints the list size at build.
- **Why:** Billy, 2026-11-26, q2dm1/q2dm1pro: too often everyone ended up in that room or in the water. Stock picks a random area index and takes the first acceptable area from there,
  accepting any swimming area outright while a floor area must pass the ground check -- so the pool
  is a goal far more often than its size, and an area just after a long run of rejected ones is
  favoured. The same water time with stock bots (planner off, or no IG switches at all) showed it was
  the goal, not the movement.
- **Measured:** q2dm1 + q2dm1pro, 4 bots, fights on, 6 seeds, off vs on: bot time in the pool room
  (x -100..720, y -140..330) 7.4 -> 4.0% and 10.7 -> 7.9%; time in water 5.1 -> 2.5% and 7.0 -> 4.5%;
  water entries per bot-minute 0.55 -> 0.36 and 0.84 -> 0.61. Frags, accuracy, hooks, speed and
  upper-level time within noise. 28 maps x 2 seeds, 5 bots, off vs on: every pooled figure level (frags
  4.48 vs 4.43, 338 vs 337 u/s, slingshots 5.49 vs 5.55, crowded 31.8 vs 31.1%); per-map flags with 2
  seeds go both ways (semper06 frags -0.8, alkdm15 +0.4, fragile crowded -17 pts), read as noise.
- **Tested:** on 27913 (Billy, from 2026-11-26).

## IG-43: `ig_botpadreach` -- routes through straight-up jump pads (off)

- **Requirement:** `ig_botpadreach 1` (libvar `ig_padreach`; only with the bots' hook, read at map
  load). For each trigger_push that throws (nearly) straight up -- under 200 u/s across, 300+ up --
  whose pad area has no pad route out, IG_PadReachAtLoad (botlib/be_ig_hook.c, after the links and
  settings are set up, before the routing) takes the top of its arc and, from it, the floors in
  sight 150-900 units across, 350 below to 32 above the top, no lava/slime/pad, in the pad's routing
  cluster (the routing ignores a route out of its cluster); the farthest in each of 8 directions
  becomes a TRAVEL_JUMPPAD route (time: up + 0.3 s hook flight + distance/800 + `ig_padreachprice`
  0.2 s). The pad area's block of routes moves to the end of the table, so no other route number
  changes (the climb tables and recorded routes name routes by number); IG-6's per-route marks grow
  with it. In the flight the planner's pad top (IG-40, `ig_planpadsling`) hooks toward the landing
  or along the route past it; anchors toward the landing were added because the drill's goal is the
  landing itself. Log: `ig: padreach area A -> B end x y z time t top z`.
- **Why:** Billy's pad trick (recorded 2026-11-25, IG-40 "Pad top"): q2rdm11's up-pads lead nowhere in
  bspc's routes (air control alone cannot leave them), so bots never took them (0 launches in 6
  matches) and one dropped onto them bounced forever (IG-42).
- **Measured:** q2rdm11: 15 routes from 2 pads (1600 768: 8; the one at -832 960 already had a pad
  route; 1152 192: 7); tltf2: 1 pad, every floor in another cluster, none. Pad drill (`ig_paddrill 1
  ig_paddrillforce 1`, one bot, peace; testing aid: placed 48 units short of each new route in turn
  with its landing as goal, "ok" standing on that floor within 6 s): the near floors (6 routes) are
  reached by riding alone either way; the far ones, Billy's walkway among them: ride only 0/54,
  with the pad top 54/66 (route 4053 18/18, 4059 16/16, 4060 15/16, the twin's 4063 5/16). In play
  bots seldom pass those pads (0.14% of their time within 300 units) and the hook climbs beside
  them are as cheap, so the routes are rare -- but 28 maps x 2, all on vs off: everything level;
  q2rdm11 358.7 vs 348.8 u/s and upper level 54.8 vs 50.0% (both intervals exclude 0), frags 4.20 vs
  4.42 (noise).
- **Tested:** on 27913.
