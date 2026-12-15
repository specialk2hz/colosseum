![Colosseum - one library, one venue, many rulesets](.github/banner.png)

# Colosseum

One modern Quake II game library that unites baseq2, both mission packs, Threewave CTF, Rocket Arena 2 and OSP Tourney DM on a single Q2PRO-derived code base, with the Gladiator Bot's commands and botlib support added on top.

One library, one venue, many rulesets, with Mr. Elusive's Gladiator bots as the opponents.

* [What you get](#what-you-get)
* [Requirements](#requirements)
* [Installing](#installing)
* [Bots](#bots)
* [Playing](#playing)
* [Configuring](#configuring)
* [Securing your server](#securing-your-server)
* [Known limitations](#known-limitations)
* [Releases](#releases)
* [Documentation](#documentation)
* [Reporting a bug](#reporting-a-bug-and-asking-for-help)
* [Licence](#licence)
* [Credits](#credits)

Building Colosseum, and the checks that come with it, are in [`DEVELOPMENT.md`](DEVELOPMENT.md).

## What you get

One library provides seven rulesets. `g_ruleset` sets one at startup, and it stays fixed for the rest of the map:

| ruleset | what it is |
|---|---|
| `dm` | OSP Tourney DM's RegularDM - baseq2 deathmatch, with the tourney match system over it |
| `dmpro` | OSP QualifierDM (like usual DM but with ready up phase) |
| `tdm` | OSP TeamPlay |
| `duel` | OSP 1-vs-1 |
| `ctf` | Threewave Capture The Flag 1.52 |
| `arena` | Rocket Arena 2 v2.25 |
| `sp` | the three campaigns - baseq2, The Reckoning, Ground Zero - single and co-op |

The first four are OSP Tourney DM v2.75's four structures of play.

`xatrix` and `rogue` are **content layers**, orthogonal to all seven and valid with any of them: set either to 1 and that mission pack's monsters, weapons and items are available in whatever ruleset is running.

Six small Gladiator Bot features have been ported over from the Gladiator Bot game library as well: the game log, client lag simulation, two trigger entities from 1999, the rotating button, and the eye/chasecam observer. `sv extras` reports which of them are on.

Bots play in every ruleset but `sp` - all six multiplayer ones. They load, spawn, navigate, fight and chat, and each ruleset has its own way in: under `ctf` a bot joins the team that `botctfteam` selects, under `arena` it queues for the arena that the `arena` cvar picks, and under the four OSP rulesets they enter the match and ready up after `bots_warmuptime`. 32 of them on `q2dm1` cost about 2.5 ms out of each 100 ms server frame, which `sv botperf` reports.

## Requirements

**An engine.** Colosseum is a plain Quake II game library and doesn't patch the game engine. What it needs is an engine that speaks one of the two game APIs it can be built for:

| engine | the build to use |
|---|---|
| [Q2PRO](https://github.com/packetflinger/q2pro) with `USE_NEW_GAME_API` - **recommended** | the default (`GAME_API_VERSION_NEW`, 3302) |
| [R1Q2](https://github.com/tastyspleen/r1q2-archive), [Yamagi Quake II](https://github.com/yquake2/yquake2), [Quake II RTX](https://github.com/NVIDIA/Q2RTX), id's own 3.20, or a Q2PRO built without `USE_NEW_GAME_API` | `API=old` (`GAME_API_VERSION_OLD`, 3) - see [`DEVELOPMENT.md`](DEVELOPMENT.md#the-old-game-api) |

**Q2PRO is the recommended engine and the one the tests run against.** It is the only engine that offers the current game API, so it is also the only one whose HUD has room for 64 readouts instead of 32 - **stat slots**, as `sv slots` calls them. That spare room is what lets `ctf` show a second powerup timer.

**R1Q2 and Yamagi Quake II can run Colosseum as well**, on the `API=old` build. If you hand them the default build instead they will refuse to load it, naming the API version.

Engines disagree about what to call the file: Q2PRO wants `game<cpu>.so`, R1Q2 the same shape (`gamei386.so`, `gamex86_64.so`), Yamagi a flat `game.so`. Name it whatever yours looks for.

**On macOS**, the release packages need macOS 10.13 or later on an Intel Mac, and macOS 11 or later on Apple Silicon.

**Game data.** Colosseum ships code and configuration, but none of the game assets, and it loads against the **original 1998 maps and paks**. Every one of these is somebody else's data, and you supply it:

* **Quake II** - **mandatory.** The retail game, from the CD, [GOG](https://www.gog.com/en/game/quake_ii_quad_damage) or [Steam](https://store.steampowered.com/app/2320/QUAKE_II/). Every ruleset is played on its data, and it is the one thing nothing works without.
* **The Reckoning** - *optional*, needed for `xatrix 1` and for that mission pack's campaign. Retail: GOG's [Quake II: Quad Damage](https://www.gog.com/en/game/quake_ii_quad_damage) is the base game and both mission packs in one purchase.
* **Ground Zero** - *optional*, needed for `rogue 1` and for that mission pack's campaign. Retail, in the same bundle as The Reckoning.
* **Threewave Capture The Flag** - *optional*, needed for the `ctf` maps, player skins and tech icons. Free since 1999: [`q2ctf150.zip`](https://www.gamers.org/pub/mirrors/ftp.idsoftware.com/quake2/ctf/q2ctf150.zip) (9 MB) at id software's mirror.
* **Rocket Arena 2** - *optional*, needed for the `ra2map*` maps the shipped `arena.cfg` describes. Free since 1999: [`ra2250cl.exe`](https://www.gamers.org/pub/mirrors/ftp.planetquake.com/servers/arena/ra2250cl.exe) (41 MB), the v2.50 client, which carries all of `ra2map1`-`ra2map28`.
* **The Gladiator Bot assets** - *optional*, needed only if you want bots. Free since 1999: [`gladq2096_win32-x86.exe`](https://mrelusive.com/oldprojects/gladiator/ftp/gladq2096_win32-x86.exe) (1.1 MB), whose `pak7.pak` is the part that matters; the [Gladiator download page](https://mrelusive.com/oldprojects/gladiator/download.shtml.htm) has the two Linux archives of the same release. The [Bots paragraph](#bots) covers what else they want.

So only the two mission packs cost money, and a server that runs `dm`, `dmpro`, `tdm` or `duel` on the stock maps needs nothing beyond retail Quake II - plus the bot assets, if you want bots.

A ruleset started without the data it wants still runs - it just loads whatever map you give it. `arena` on `q2dm1` is a working arena server; it is simply not the one `arena.cfg` describes.

## Installing

**Everything goes in one `colosseum/` folder**: the game library, the config set from this repository, the paks the rulesets play on, and everything the bots need. **A release package is that folder, already assembled** - unpack it and copy its `colosseum/` into place; the paks are the only thing you add. Which folder it goes in depends only on how your Q2PRO was installed, and there are two cases:

| your Q2PRO | put `colosseum/` here |
|---|---|
| unpacked into a directory of its own - **always the case on Windows** | beside the engine: `Quake2\colosseum\`, `quake2/colosseum/` |
| installed by a Linux distribution package | in your home directory: `~/.q2pro/colosseum/` |

If you are not sure which one you have type `path` at the engine's console - it prints the directories it is actually searching. A package-installed engine shows `/usr/share/...` and `~/.q2pro/...` entries; an unpacked one shows only paths under its own folder. On R1Q2 or Yamagi the home directory is that engine's own rather than `~/.q2pro/`, and `path` will name it.

**The library is the one file that is fussy about its name.** It is named for the platform it was built for - `gamex86_64.dll` or `gamex86.dll` on Windows, `gamex86_64.so`, `gamei386.so` or `gamearm64.so` on Linux, `gamex86_64.dylib` or `gamearm64.dylib` on macOS. Take it from a release or build it yourself ([`DEVELOPMENT.md`](DEVELOPMENT.md#building)). A release package carries **two** builds under that one name, both inside its `colosseum/`: the one in the folder itself is for the new game API, and `colosseum/oldapi/` holds the old one. Find your engine in the table in [Requirements](#requirements); if it wants the classic ABI, copy that second file over the first and delete the `oldapi/` directory, and either way rename it to whatever your engine looks for - Yamagi, for one, wants a flat `game.so`. The engine only ever looks for a library in the gamedir itself, so the spare build sits in that subdirectory doing nothing until you use it.

**Nothing in the config set is required.** The code carries a default for every cvar, and most of the set is those defaults written down so you can see and change them; the per-ruleset configs also choose a few values of their own -- the bot fill on, a match's limits -- and say so where they do. `colosseum/README.md` says what each file is.

### The paks

The engine searches exactly two places: the gamedir it is running - `colosseum/` - and `baseq2`. It never looks anywhere else, so a `ctf/` or `xatrix/` folder sitting beside them is invisible to the mod, and **every mod's paks have to be copied into `colosseum/`**. Retail Quake II's own paks are the exception: they stay where they are, in `baseq2/`.

**Every one of these mods ships its data as `pak0.pak`**, so they have to be renumbered on the way in or each would overwrite the last. Keep Quake II's own `pak<n>.pak` naming and **number them from 0**: `colosseum/` counts on its own, with nothing carried over from `baseq2/`. The two directories never collide: the engine keeps them apart and searches the gamedir ahead of `baseq2` whatever the numbers are, so a `colosseum/pak0.pak` and a `baseq2/pak0.pak` sit side by side without either one touching the other.

What a number does decide is the order **within** `colosseum/`: a **higher number is loaded later and wins** where two archives carry the same file. That is why the order in the table below is the one to keep: the mission packs first, then the mods the rulesets come from.

| you want | copy these files | into `colosseum/` as | which gives you |
|---|---|---|---|
| to play at all | nothing to copy - retail `pak0.pak`-`pak3.pak` stay in `baseq2/` | - | the retail game, which every ruleset is played on |
| `xatrix 1` | `pak0.pak` from **The Reckoning** | `pak0.pak` | the pack's monsters, weapons, items and its campaign maps |
| `rogue 1` | `pak0.pak` from **Ground Zero** | `pak1.pak` | the same for Ground Zero |
| `ctf` | `pak0.pak` and `pak1.pak` from [`q2ctf150.zip`](https://www.gamers.org/pub/mirrors/ftp.idsoftware.com/quake2/ctf/q2ctf150.zip), **Threewave Capture The Flag** at id's own mirror | `pak2.pak`, `pak3.pak` | `q2ctf1`-`q2ctf8`, the CTF player skins and the tech icons |
| `arena` | `arena/pak0.pak`, `arena/pak1.pak` and `arena/pak2.pak` from the **Rocket Arena 2** v2.50 client [`ra2250cl.exe`](https://www.gamers.org/pub/mirrors/ftp.planetquake.com/servers/arena/ra2250cl.exe) | `pak4.pak`, `pak5.pak`, `pak6.pak` | `ra2map1`-`ra2map28`, which is what the shipped `arena.cfg` addresses |
| bots | **`pak7.pak`** from the original Gladiator Bot v0.96 release - [`gladq2096_win32-x86.exe`](https://mrelusive.com/oldprojects/gladiator/ftp/gladq2096_win32-x86.exe), an InstallShield installer (7-Zip can open it); the two Linux tarballs on the [download page](https://mrelusive.com/oldprojects/gladiator/download.shtml.htm) hold `pak7.pak` as a plain archive entry | `pak7.pak` - **unchanged** | the botlib's weapon, item, sound and chat configs |
| `sp` | nothing beyond the above | - | baseq2's campaign from the retail paks, and a mission pack's campaign once its row is done |

If you install only some of the mod rows, the numbers close up: take the ones you want, keep this order, and number them from 0 with no gaps.

**The bot pak is the one row that is never renamed.** It stays at 7 no matter how many of the rows above it you installed, so `colosseum/pak7.pak` is a straight copy of the file the Gladiator release ships, under the name it already has.

The RA2 download is a Windows self-extractor, and also an ordinary zip archive that `unzip` opens on any platform; its three paks are under `arena/` inside it. Take a `*cl.exe` **client** package and not a `*sv.zip`, which holds the mod's own library and no maps at all. The v2.20 client on that mirror is two paks rather than three and stops at `ra2map17`; the `*up.exe` files are upgrades for an existing 2.20 install and carry `pak2.pak` only.

Two extra details: some Threewave distributions ship a loose `q2ctf4a.bsp` beside the paks, which goes in `colosseum/maps/`; and **do not** copy any pack's `game.so` or `gamex86.dll` - that is the pack's own game library, and Colosseum is what replaces it. The loose `maps/`, `music/` and `video/` directories beside those paks are not needed by a server either.

Bots need three more things than that one pak - the botlib file (`gladiator.so`/`gladiator.dll`) itself, the bot list, and one AAS file per map. **A release package brings the botlib and eight of the AAS files**, so the bot list is the only one of the three left to install. The second botlib, the [Quake III bots](#the-quake-iii-bots), keeps its own files in a directory of its own.

## Bots

The bot AI lives in its own shared library - the **botlib**, `gladiator.so` on Linux and macOS, `gladiator.dll` on Windows. It is not part of the game library: it is a separate build of a separate repository, and **every release package carries the build for its own platform**, in the `colosseum/` folder of the package. That is the same `colosseum/` folder everything else goes in, and three files belong beside it:

```
colosseum/gladiator.so        the botlib, built for this platform -
                              in the release package already
colosseum/pak7.pak            its weapon, item, sound and chat configs,
                              copied straight across under its own name
colosseum/botcfg/bots.cfg     the bot list
colosseum/maps/q2dm1.aas      one AAS file PER MAP - q2dm1..q2dm8
                              are in the release package already
```

All three come from the `gladiator-bot-restored` submodule at `vendor/gladiator-bot-restored/`: the botlib is built there (`make botlib GLAD_SERVERFIX=1`, see [`DEVELOPMENT.md`](DEVELOPMENT.md#building-the-botlib) - that flag is what the packaging job passes, and without it you get the 1999 bugs faithfully, one of which overruns a fixed array on densely subdivided maps), and `pak7.pak` and `bots.cfg` are in its `assets/`. A package spares you the first of those - the packaging job builds the botlib with the same compiler it built the game library with, so the two match by construction - and the pak and the bot list are the Gladiator distribution's own files, which this project does not ship. Build the botlib yourself for a platform no package covers, or to run a commit other than the one a package was cut from.

**The shipped botlib is [`gladiator-bot-restored`](https://github.com/Niehztog/gladiator-bot-restored), GPL like the rest of this distribution**, built from the commit this repository's submodule pins at the tag the package came from. Its source is that repository.

The AAS files - Area Awareness System, the botlib's own navigation data - are the exception, and the eight that matter most are already done. **q2dm1 through q2dm8 ship in the package**, under `colosseum/maps/`, exactly as OSP Tourney DM 2.0 precomputed them in 1999 - the same files its own `README.txt` announced as "ALREADY CONVERTED AND COMPUTED". They are fetched from OSP's download host at release time and checksummed into the package. They are not this project's work and carry no licence text of their own; they are here because a bot on a map with no AAS file does not appear at all. Any other map needs one made, with the map-prep tool in the submodule's `tools/vendor/bspc/`.

Miss `pak7.pak` and the botlib loads, says *"couldn't load the weapon config"* and unloads itself. The botlib can fall back to reading real files instead of pak entries, so it is possible to unpack `pak7.pak` into the gamedir rather than leaving it packed; `InitGame` prints which of the two is in place. Miss the `.aas` and it loads, refuses the map with **`no AAS file available`**, and every bot that wanted it is destroyed. On the console that reads as `gladiator.so not available`, and no bots appear.

**Every map needs a pre-computed AAS file, and the eight for the stock deathmatch maps ship with the release.** On Windows the botlib can start one itself: with `autolaunchbspc 1`, and `winbspc.exe` from the submodule's `tools/vendor/bspc/` copied into the gamedir, a map with no AAS file starts WinBSPC on it in the background, and bots cannot play that map until the file exists. The libvar is off by default and does nothing on other platforms. Turn it on in `server.cfg`, whose own `autolaunchbspc 0` would undo a `+set` of it on the command line. Making one by hand is two steps:

1. `bspc -bsp2aas <map>.bsp` for the geometry - the 1999 tool, in the submodule's `tools/vendor/bspc/`. On Windows you can use `winbspc.exe` from the original Gladiator distribution, which offers a clickable UI. A map it refuses with `**** leaked ****` usually yields to `-nocsg`, which skips the brush chopping the leak test runs on;
2. one load of that map with the botlib ingame, which computes reachability and clustering itself and writes the finished file (minutes, not seconds).

**Every build in that directory is v1.4**: `bspc.exe` and `winbspc.exe` for Windows, and `bspci386` for Linux, the build the 1999 Linux release shipped. v1.4 reads a map straight out of a `.pak`, which is the worked example it prints when run with no arguments: `bspc -bsp2aas 'pak1.pak/maps/q2dm*.bsp'`.

### The Quake III bots

A second botlib ships beside Gladiator's: **the Quake III Arena bot**, adapted to Quake II by [`q3a_bot_backport_for_q2`](https://github.com/Niehztog/q3a_bot_backport_for_q2) - Sarge, Anarki, Xaero and the rest, with Quake III's AI and its five skill levels. Every release package carries it as `colosseum/q3bot.so` (`q3bot.dll` on Windows), and everything else it reads lives in one directory of its own, `colosseum/q3bot/`, so its files can never be mixed up with Gladiator's, which have the same names in another format:

```
colosseum/q3bot.so               the botlib, built for this platform -
                                 in the release package already
colosseum/q3bot/bspc             its map-prep tool - in the package too
colosseum/q3bot/botfiles/        its characters, chats and weights
colosseum/q3bot/bots.cfg         its bot list
colosseum/q3bot/maps/q2dm1.aas   one AAS file PER MAP, its own format
```

**Its bot files and bot list are Quake III Arena data and are not in the package**: copy the backport's `assets/botfiles/` to `colosseum/q3bot/botfiles/`, and the `bots.cfg` inside it to `colosseum/q3bot/bots.cfg`. **Its AAS files are made per map with the `bspc` beside it**, in seconds, straight out of the map's pak - Gladiator's AAS files in `colosseum/maps/` are another format and are not read:

```
cd colosseum/q3bot
./bspc -bsp2aas /path/to/baseq2/pak1.pak/maps/q2dm1.bsp -output maps/
```

Rocket Arena's maps convert the same way, out of the arena paks, at ten to sixty seconds each - all but one: that `bspc` finds a leak in `ra2map16`'s arena 5 that Gladiator's does not, and writes no AAS file for it. With `botlibs "q3 gladiator"`, that map gets Gladiator's bots instead.

**Offering it** is one setting. `botlibs` lists the botlibs the server offers, in order of preference - `gladiator`, the default, is the server as it always was:

```
set botlibs "q3 gladiator"   // Quake III bots, Gladiator's where a map has no Quake III AAS file
set botlibs q3               // Quake III bots only
set botskill 3               // the skill of a bot nobody chose one for, 1..5
```

The first botlib the list names that can play the map is the one the fill, `sv addrandom` and the bot votes add from, so a rotation with Quake III AAS files for some maps and Gladiator's for others keeps its bots on every map. Both can play in one game: `sv addbot Sarge 4` adds a Quake III bot by name at a skill, `sv addbot "Adrenaline Hunk"` a Gladiator one, and each bot runs on its own botlib. **`sv botlibs`** prints, per botlib, whether it is offered, its library, its bot list, the AAS file it found for this map and whether it can play it - the one place to look when a botlib's bots do not appear.

For the players, the bot menu lists each botlib's bots under its name, and a Quake III bot asks for one of Quake III's five skills - *I Can Win* to *Nightmare!* - before it is added; under the four OSP rulesets the vote menu's bot picker marks a Quake III bot `Q3|` and a Gladiator one `GB|`.

**Their player models.** The bots wear their Quake III player models (`sarge/default`, ...), which Quake II clients do not have, so they show as `male/grunt` until the models are converted. The models are Quake III Arena and Team Arena data, so they are not in the package: convert them from your own copy of the games with [`q3player2md2`](https://github.com/Niehztog/q3player2md2), which needs Python 3 with NumPy and Pillow:

```
git clone https://github.com/Niehztog/q3player2md2 && cd q3player2md2
python3 q3player2md2.py --q3 <quake3>/baseq3 --q2 <quake2>/baseq2 --q2 <quake2>/xatrix --q2 <quake2>/rogue --all
python3 q3player2md2.py --q3 <quake3>/baseq3 --q3 <quake3>/missionpack --q2 <quake2>/baseq2 --q2 <quake2>/xatrix --q2 <quake2>/rogue fritzkrieg pi
```

The first line converts every Quake III model, and the second converts Team Arena's two bots. Passing the mission packs' data with `--q2` puts their weapons in the bots' hands. Copy everything in `out/players/` into `baseq2/players/` of every Quake II installation that plays with the bots. The other way out is to change the skins in `q3bot/bots.cfg` to stock Quake II ones.

## Playing

Colosseum is a game library, so you play it with the Quake II you already have - there is no separate Colosseum program. On a listen server (your own client hosting the game) everything works exactly as it does on a dedicated one, bots included.

**There are two ways to start a match, and they come to the same thing.** Colosseum is configured entirely with cvars, so you can either hand the engine the whole set on its command line or type the same lines at its console. Nothing is available one way and not the other.

**Option 1 - the command line.** `+` before each command, `+map` last:

```sh
q2pro +set game colosseum +set maxclients 32 +exec configs/dm.cfg +map q2dm1
```

**Option 2 - the console.** The same four commands, typed into an engine that is already running and not connected to anything (`~` opens the console):

```
set game colosseum
set maxclients 32
exec configs/dm.cfg
map q2dm1
```

Either way, the order is what matters:

* **`game` goes first.** Nothing can `exec` a file out of a gamedir the engine is not searching yet. With no server running, `game` takes effect the moment you set it, which is what makes the console route work at all.
* **`map` goes last.** `maxclients` and `g_ruleset` are **latched**, meaning the server reads them when the map loads and not before.
* **On the command line every `+set` runs first**, wherever it stands: Q2PRO applies all of them before any other `+` command. So a `+set` of something a config also sets is undone by that config's `+exec`. `server.cfg` leaves the ruleset, both content layers, the modifiers (`runes`, `teamplay`, `hook`) and `bots` unset for exactly that reason, and a `configs/<ruleset>.cfg` sets only the first of them -- choosing it is what that file is for -- so the rest can be chosen per launch; anything else they set is theirs, and is changed by editing the file or by typing it at the console after the `exec`.
* **Raise `maxclients` before that.** Q2PRO defaults it to **8** - the engine registers it before the game library loads, so the library's own default never applies - and it is the ceiling on everything else: how many bots the fill may add, how large a CTF side can be, how long an arena's queue may get. At 8 the fill takes every seat on the larger maps and the next person to arrive is turned away as full (see *Leave room for people* under [Once the map is up](#once-the-map-is-up)). The lines below use 32.

### One line per ruleset

Each `configs/<ruleset>.cfg` execs `server.cfg` and then sets `g_ruleset` itself, so exec'ing one is all it takes to choose a ruleset. Each one here is paired with an exemplary map its ruleset was written for:

```sh
q2pro +set game colosseum +set maxclients 32 +exec configs/dm.cfg    +map q2dm1     # free-for-all deathmatch
q2pro +set game colosseum +set maxclients 32 +exec configs/dmpro.cfg +map q2dm1     # qualifier: ready up, top N qualify
q2pro +set game colosseum +set maxclients 32 +exec configs/tdm.cfg   +map q2dm1     # two teams, captains, overtime
q2pro +set game colosseum +set maxclients 32 +exec configs/duel.cfg  +map q2dm1     # 1v1, everyone else in the queue
q2pro +set game colosseum +set maxclients 32 +exec configs/ctf.cfg   +map q2ctf1    # Threewave capture the flag
q2pro +set game colosseum +set maxclients 32 +exec configs/arena.cfg +map ra2map1   # Rocket Arena 2
q2pro +set game colosseum +set maxclients 32 +exec configs/sp.cfg    +map base1     # the single player campaigns, in co-op
```

For the console form of any of these, drop the `q2pro`, the `+` signs and the trailing comment, and type the four commands in that order. These configs spawn the right number of bots for the map on their own.

Two of the lines above need data this project does not ship: `q2ctf1` wants Threewave's paks, and `ra2map1` wants Rocket Arena's ([The paks](#the-paks)). Without them neither line fails - each just loads whatever map it is given. The content layers are orthogonal to all seven: add `+set xatrix 1` or `+set rogue 1` to any line to bring that mission pack's monsters, weapons and items into it. That combination is one of the things Colosseum is for - CTF, RA2 or even TDM played with The Reckoning's or Ground Zero's weapons and items.

### Once the map is up

**Stop the game from pausing on you.** Q2PRO pauses whenever the console or a menu is up and only one client is connected - and bots are fake clients the engine never counts, so a server full of them still looks like one. Drop the console with `~` and type:

```
cl_autopause 0
```

**Add bots.** They need the botlib file, its pak, the bot list and an AAS file for the map - a release package brings the first and the eight stock deathmatch maps' AAS files, the other two are yours to install, and the [Bots paragraph](#bots) is the procedure. Without them this does nothing and the rest still works. At the console:

```
sv addrandom 3       // three bots picked from the bot list
sv addrandom         // just one
sv removebot all     // clear them out again

botfill 1            // hold the server at the optimal number for the current map
minimumplayers 4     // ...or at four, bots making up the difference (ctf, arena)
```

`sv addbot` names one instead: `sv addbot Sarge 3` takes a bot out of the bot lists by its name, with a skill for a [Quake III bot](#the-quake-iii-bots), and the long form wants all four of `<name> <skin> <charfile> <charname>`; it prints its own usage if you give it fewer. As the host of a listen server you can also just type `menu` with no password and drive the 1999 bot menu instead - under `ctf` and `arena`, because under the four OSP rulesets `menu` is tourney's own menu. With `serveronlybotcmds` at its default of 1, the commands that manage bots (`addbot`, `addrandom`, `removebot`, `becomebot`, `botpause`) stay console-only and the bot menu wants the rcon password from everybody but that host. The few a bot itself types - `name`, `skin`, `gender`, `teamhelp`, `teamaccompany`, `checkpoint`, `gps` - are client commands whatever it says, and `bbox` needs only `cheats`.

**The last two are settings rather than one-shot commands**, and they are how the server keeps itself populated instead of you adding bots by hand after every map change. The server re-checks them every few seconds, adding bots up to the target and removing them again as real players arrive; observers and spectators are counted out, so a full crowd of them does not hold bots back.

`minimumplayers` is one flat count for the whole server. **It goes by two names**, depending on the ruleset: `minimumplayers` under `ctf` and `arena`, and `bots_minplayers` under the four OSP rulesets (`dm`, `dmpro`, `tdm`, `duel`). Both names are registered under every ruleset, so setting the wrong one is accepted at the console and then quietly ignored - which is the one thing to get right here. **Under the OSP four it takes a second setting as well**: tourney runs its flat count only with `bots_autoload` 2, 3 or 4 (3 or 4 under `duel`), and reads that when the game starts and when a vote changes the config, not live - so both go in the config, before the map loads. The shipped configs set `bots_autoload 0`, which runs no flat count at all.

`botfill 1` determines the ideal target player count based on ruleset and map instead of taking a number from you. Each ruleset determines the bot count in its own way:

* `dm` and `dmpro` - The number of bots depend on how many spawn points the map has.
* `ctf` - half the spawn points the whole map shares, or one of the two bases if a base has fewer, then doubled so the two sides come out even.
* `tdm` and `duel` - a full team on each side: `2 * team_maxplayers` under `tdm`, and 2 under `duel`, whose teams are one player each whatever `team_maxplayers` says.
* `arena` - For non-pickup arenas: a full team on each side as configured in `arena.cfg` (`playersperteam`, 1 where an arena names none), for pickup arenas: the amount of the arena's own spawn points. With nobody on the server yet the bots wait together in one arena - the one already holding the most of them, else the lowest-numbered pickup arena that will seat a bot, else the lowest-numbered arena that will - and follow the first person to join a team somewhere else.

One switch, then, and a count that follows the map instead of one you have to guess again after every map change. It defaults to `0`, which leaves the flat count above in charge.

`maxclients` caps both settings, and under `ctf` and `arena` so does the bot list: once every bot `bots.cfg` names is in the game, neither setting seats more. The four OSP rulesets seat a second copy of a character under a suffixed name instead, so there only `maxclients` limits them. To check that yours took effect, run `sv ruleset` - it prints a `botfill` line naming the ruleset, the target in force, and where that number came from.

**Leave room for people.** The target is the game's number rather than yours, so a `maxclients` at or below it means the bots take every slot on an empty server and somebody arriving finds it full - the fill only gives a seat back to a player who is already on the server. Set `maxclients` above the target that `sv ruleset` prints, and the seats above it stay open.

Every shipped config that takes bots already carries both lines the same way: `botfill 1`, with the flat count zeroed beside it, so the server sizes itself to whatever it is running - all six of `dm`, `dmpro`, `tdm`, `duel`, `ctf` and `arena`. `sp` has no bots and sets neither. Under `duel` that target is exactly 2, so a duel server left alone bot-duels itself and a person arriving joins the queue behind them; `sv removebot all`, or `botfill 0` with a flat count beside it - and under the OSP four the `bots_autoload` above - is the way back to a fixed number.

**Letting the players decide.** Both settings are yours, but the people on the server can be given a say in them, and each ruleset family has its own way of asking:

* `dm`, `dmpro`, `tdm`, `duel` - `set vote_enable_bots 1` opens the three bot rows of the vote menu (`vote addbot <n>`, `vote rembot <n>`, `vote specbot <n>` at the console). A passed `rembot` takes bots off the server *and* lowers the target by the same number for the rest of the level, so the fill does not put them back a few seconds later. It can go all the way to none. The next level starts from your settings again.
* `arena` - the arena's own `bots` switch, votable where `arena.cfg` says `allowvotingbots: 1`, or where `set ra_allowvotingbots 1` says so for every arena whatever the file carries. The bots leave that arena and no more are sent to it.

Both are off by default, because a vote that can empty the server of opponents is a bigger lever than one that changes the fraglimit.

**Telling bots from people.** Every bot's name is shown with a tag in front - `[BOT]Sarge` on the scoreboard, in the obituaries and in chat, under every ruleset, and in server browsers' player lists on the engine image in `server/`, whose status patch lists the bots by the name the game shows. `botnametag` sets the tag, and `set botnametag ""` turns it off. A change reaches the bots already in the game at once - under the four OSP rulesets a bot that joined in the last few seconds takes it when it next respawns. The game adds the tag itself: `bots.cfg` and the character files keep the bots' own names, and `sv removebot Sarge` and `sv removebot [BOT]Sarge` both work. A Quake II name holds fifteen characters, and the tag counts towards them, so a long bot name loses its end: "Shotgun Messiah" becomes `[BOT]Shotgun Me`. People cannot wear the tag: a player who joins as `[BOT]Nils`, or renames to it, plays as `Nils` - in the game, in `status` and in server browsers - and is told why on a rename.

Then `~` again to close the console, and play.

### Running a dedicated server

The same lines, with the dedicated binary and no client:

```sh
q2proded +set game colosseum +set maxclients 32 +exec configs/dm.cfg  +map q2dm1
q2proded +set game colosseum +set maxclients 32 +exec configs/ctf.cfg +map q2ctf1
```

The console option described above is not available here. A dedicated server does have a console, but there is no engine already running to type into before the server starts, so the command line is the whole start and `server.cfg` or an `autoexec.cfg` in the gamedir is where everything else goes. `sp` is the one ruleset a dedicated server cannot run as written: single player needs a client, so it runs as co-op, which is what `configs/sp.cfg` already sets.

If you mean to put it on the public internet, [Securing your server](#securing-your-server) is the checklist.

### What the server actually decided

Four console commands report it, and they are the quickest way to check that a start-up line did what you meant:

| command | answers |
|---|---|
| `sv ruleset` | which ruleset resolved, from which input, and which content layers are on |
| `sv slots` | the stat-slot map and the statusbar this ruleset composed |
| `sv extras` | which of the Gladiator extras are in force |
| `sv botperf` | what the bots cost per frame |

### What the console log says about a session

Every ruleset writes the same two lines, so a log reader needs one pattern
rather than seven:

```
(Nils connected from 192.0.2.17)
(Java Man connected from SERVER_BOT)
(Nils disconnected from 192.0.2.17)
```

The address is the one the client connected from, with the port stripped, and a
bot says `SERVER_BOT` where a person's address would be - so a log can tell a
real player from a filled seat, which is what a player counter needs. Nothing
on a dedicated server turns these off; only a listen server in single player
(one client slot) writes neither line.

Anchor a pattern on the space: `disconnected from` contains `connected from`,
so match `\(.+ connected from ` and not the bare substring. Match the whole line
if you want only arrivals.

Both lines go to the console, which means the server's `logfile`. What a
ruleset says to the *players* on the same event is its own - `X disconnected`,
or Tourney's `X wimped out and left. (clients = 3)` - and appears in the console
too, because a dedicated server echoes everything broadcast. Those are
announcements; the bracketed pair above is the record.

## Configuring

Folder `colosseum/` in this repository provides a default gamedir config set - the same one a release package already has in its own `colosseum/`, beside the library. Put it in the gamedir and `exec configs/<ruleset>.cfg` for the ruleset you are running:

| file | what it is |
|---|---|
| `server.cfg` | the shared defaults, every one of them the code's own. The per-launch choices - ruleset, content layers, modifiers, `bots` - are there as comments rather than set, so a `+set` on the command line keeps them |
| `configs/<ruleset>.cfg` | one per ruleset: `dm`, `dmpro`, `tdm`, `duel`, `ctf`, `arena`, `sp` |
| `arena.cfg` | Rocket Arena 2's own arena-definition file, read under `arena` |
| `motd.txt` | the message of the day, shown by the arena menu and to anybody joining one of the four OSP rulesets |
| `botcfg/` | where the bot list goes; the list itself comes with the botlib |

There is deliberately **no `default.cfg`** in that set: the name is id's, it ships inside `baseq2/pak0.pak`, and it holds all 68 key bindings a client starts with. A file of ours by that name would leave a joining client with no bindings at all.

The inventories are kept with the code rather than written from memory - the first two are generated from the source and annotated:

* [`docs/cvars.md`](docs/cvars.md) - every cvar, its default, its flags, and which ruleset owns it
* [`docs/commands.md`](docs/commands.md) - every client and server command, and whether it is server-only
* [`docs/entities.md`](docs/entities.md) - every entity the spawn table accepts, as the union of all donors' keys

## Securing your server

* the server should run as an unprivileged user, in a directory it does not share with anything else
* set a `rcon_password` which is not easy to guess
* set `serveronlybotcmds` to 1 (its default) and leave `autolaunchbspc` at 0
* set `cheats` to 0
* leave `netlog` empty - the name still resolves and does nothing, but an operator who set it expected something

## Known limitations

* **AAS files are per map, and eight of them ship.** q2dm1 through q2dm8 are in the package; on any other map there are no bots until one has been made, by the two steps above.
* **Savegames can not cross the two builds.** A savegame written by the default build is refused by an `API=old` build rather than misread, and the other way round.
* **Under `API=old`, `ctf` loses the second powerup timer.** Threewave already uses 0..30 of the classic 32 stat slots; the pair lives at 32/33 and is reachable only on the new game API.
* **`sp` on a dedicated server is co-op.** A dedicated server cannot run single player at all - that is the engine's rule, not this library's. So is `sp` on a listen server with more than one slot: only a one-slot server is single player, and the console says so at startup when it forces coop on.
* **The content layers do not gate spawning.** With `rogue 0`, a Ground Zero map still spawns its own monsters. What the layer decides is narrower than that: for a monster *both* packs have, it picks whose version of the behaviour is used.
* **A stock engine does not count the bots as players.** A bot is a client of the *game*, not of the engine: nothing ever connects, so no engine client slot exists for it and the server browser lists none of them - eight bots playing, and the server advertises itself as empty. It is not a Q2PRO defect; id's 1997 server, yquake2 and q2repro all report players the same way. The scoreboard, `players` and `sv clientdump` show them, because those are the game's. If you run your own engine build, [`server/`](server/README.md) carries a patch that fixes it.

## Releases

A release is a tag in [this repository](https://github.com/Niehztog/colosseum), and each one carries a package per platform and architecture: **Linux** x86-64, i386 and arm64; **Windows** x86 and x86-64; **macOS** x86-64 and arm64. There is no 32-bit macOS package, because Apple removed i386 from the OS and the toolchain.

A package holds the game library, the botlib built for the same platform, the default gamedir config set, the documentation and the eight AAS files from the [Bots](#bots) section. **Everything an engine loads is inside the package's `colosseum/`** - both builds of the library, the botlib, the configs and the AAS files - so installing is copying that one directory beside the engine; only the documentation sits outside it, to be read rather than installed. It holds no game assets: those belong to id and to the mods, and are not this project's to distribute - so `pak7.pak` and the bot list, which are the Gladiator distribution's, are still yours to install (see [Bots](#bots)).

## Documentation

| file | for |
|---|---|
| [`docs/cvars.md`](docs/cvars.md), [`docs/commands.md`](docs/commands.md), [`docs/entities.md`](docs/entities.md) | operators: what you can set, type and spawn |
| [`docs/arsenal.md`](docs/arsenal.md) | branch `arsenal`: the weapons mod, its guns, and what a player needs to play it |
| [`colosseum/README.md`](colosseum/README.md) | operators: the shipped config set, file by file |
| [`DEVELOPMENT.md`](DEVELOPMENT.md) | building the library and running its checks |
| [`SPECS.md`](SPECS.md) | the specification of record: every requirement, and the reasoning behind the merge |

## Reporting a bug, and asking for help

**Both go to the [issue tracker](https://github.com/Niehztog/colosseum/issues)**, and a question about getting a server running is as welcome there as a crash.

**Say what the server was configured as**, because one library serves seven rulesets and four content combinations, and "the bots do not appear" is a different report under `arena` than under `ctf`. The quickest way is to paste `sv ruleset`: it prints the resolved ruleset, the content layers, every modifier and a bot census in one block. Add which engine and version you run, whether you are on the default library or the `oldapi/` one, and the server console from startup to the symptom. Two things are worth ruling out first, because between them they account for most bot reports - a map with no `.aas` file beside it has no bots at all rather than bad ones ([Bots](#bots)), and no stock engine counts bots as players, so a server that looks empty in the browser is behaving as expected ([Known limitations](#known-limitations)).

## Licence

Colosseum is **GPL-2-or-later**. `LICENSE` carries the full terms, and [`SPECS.md`](SPECS.md) section 4 records the origin and licence of every path in the tree.

It incorporates source code from the Gladiator bot, whose licence asks that this be said:

    This product incorporates source code from the Gladiator bot.
    The Gladiator bot is available at the Gladiator Bot page
    http://www.botepidemic.com/gladiator.

    This program is in NO way supported by MrElusive.

## Credits

* **id Software** - Quake II, and the mission-pack sources
* **Mr. Elusive** (Jean-Paul van Waveren) - the Gladiator Bot and its botlib (`gladiator.so`/`.dll`), which Colosseum is the game side of
* **Zoid** - Threewave Capture The Flag
* **David Wright** - Rocket Arena 2
* **OSP** - Tourney DM
* **skuller and the Q2PRO contributors** - the modern engine and game API this is built on

Colosseum replaces none of them, and is not endorsed by any of them.

## Changes in this fork

This is [specialk2hz/colosseum](https://github.com/specialk2hz/colosseum), branch `instagib`, a fork of
[Niehztog/colosseum](https://github.com/Niehztog/colosseum) for a Quake II instagib server (railgun only,
offhand grappling hook) with lifelike Quake III bots. Everything above still applies: **every change is
behind its own cvar, and every cvar defaults to upstream's behaviour.** Instagib itself is a server config
built on OSP Tourney's loadout and damage cvars, not code. New code lives in `src/ig/`; upstream files only
get one-line hooks marked `// IG:`. Each change has a numbered requirement, its reason and how it was
measured in [`IG-SPECS.md`](IG-SPECS.md).

The bot brain is the fork [specialk2hz/q3a_bot_backport_for_q2](https://github.com/specialk2hz/q3a_bot_backport_for_q2)
(the `vendor/q3a_bot_backport_for_q2` submodule); the bot cvars below are passed to it as libvars.

| Cvar (default 0) | What it does | IG |
|---|---|---|
| `ig_noblaster` | Instagib loadouts start without the blaster | 1 |
| `ig_bothook` | Quake III bots use the offhand hook on climb routes; the master switch for every hook feature below (needs the OSP hook enabled) | 6 |
| `ig_botfighthook` | Hooks mid-fight, and a reposition after a kill or two misses | 10 |
| `ig_botpadhook` | Hook into a jump pad and let go just before it; a short hook toward the landing at the end of the arc | 13 |
| `ig_botstrafehack` | Bots land like Q2PRO clients (no post-landing jump lock) | 14 |
| `ig_moverec` | Logs a player's movement (`2`: bots too), for copying it into the bots | 15 |
| `ig_scoremap` | The OSP scoreboard shows the map's file name | 18 |
| `ig_votemaplist` | The vote menu's Map row opens a list to pick from | 19 |
| `ig_botaffinity` | Each bot's hook affinity (character trait 49, or worked out from its personality) decides how much it grapples | 21 |
| `ig_endvote` | When a match ends, players vote for the next map from a menu (`ig_endvotemaps` maps, default 4: the rotation's pick plus random ones from the mode's map list; `ig_endvotetime` seconds, default 15, or until everyone has voted). Console: `mapvote [n]` | 22 |
| `ig_menufast` | OSP menus redraw on the key press instead of 0.2 s after the last one | 23 |
| `ig_nofallfx` | With falling damage off (dmflags 8), a hard landing has no view dip or grunt either | 24 |
| `ig_railsplash` | Rail jumping: a slug hitting a wall or floor pushes players away from the impact, no damage (`1` the shooter, `2` everyone; `ig_railsplash_kick` 900, `ig_railsplash_radius` 120) | 25 |
| `ig_botpeace` | Bots pick no enemies and hunt nobody, they only move: for watching their movement | 27 |
| `ig_botwalkway` | Near lava, slingshots and chains stay on the walkway instead of flying off its edge | 29 |
| `ig_botunstuck` | A bot stuck inside something solid (q2dm1pro's lift) or in one spot for 10 s goes back to a spawn point, frags untouched; in CTF it dies instead (a carried flag drops there), for now | 30 |
| `ig_captimes` | CTF: each capture message shows how long the carry took, and each map keeps its fastest captures (ten players and the best bot), saved at once so restarts keep them; `captimes` in the console, "Fastest Captures" in the observer menu (a page that stays open), the top three at the level's end | 52 |
| `ig_botladder` | Bots face a ladder to climb it, as Quake II needs; the stock bots looked straight up and fell off | -- |
| `ig_botarm` | Bots arm up before any task and fight only when armed: no blaster spam, unarmed bots run, the super shotgun closes in; at their base they take the rocket launcher, spare ammo and the railgun, defenders too, and never go back for a weapon they hold (trial, CTF) | -- |
| `ig_botlibvars "ig_dash 1"` | CTF: a carrier near our base runs straight for our flag stand, no item detours or fights (on with `ig_botarm`) | 57 |
| `ig_botlibvars "ig_grabgo 1 ig_hold 1 ig_returns 1 ig_roles 1"` | CTF stances and roles (testing, together): attackers get in and get out of their base, gated on being armed, fit and not outnumbered; a carrier in a standoff holds a safe spot in our base; bots return our flag (a dropped one, the hunt for its carrier, a search of their base); roles by team share -- defender, midfielder, attackers | 57 |
| `ig_botlibvars "ig_armreach 6"` | CTF: bots re-arm only from items within that many seconds of route (the railgun keeps its own limit); defenders re-arm in our base whatever the distance | 58 |
| `ig_botlibvars "ig_rolejobs 1"` | CTF role jobs (with `ig_roles`): the midfielder escorts our carrier home and cuts off the enemy carrier while our flag is taken and theirs home; attackers return our flag in a standoff and wait in their base while our carrier runs home | 58 |
| `ig_botlibvars "ig_prefire 1"` | CTF: a bot in our base that sees an enemy coming for our flag times rockets to land on the stand as it gets there, or holds the railgun on the stand | 60 |
| `ig_botlibvars "ig_guard 1"` | CTF: defenders hold guard spots that see our stand and the ways in, picked at map load, moving between them, instead of pacing on the flag | 60 |
| `ig_hud` | CTF: two small HUD lines -- your role (as the My Role menu shows it) under the team scores, and your speed low in the middle over the weapon icon; `hudrole` / `hudspeed` turn either off for yourself | 64 |
| `ig_botrolemenu 1` | CTF: a My Role row in the main menu and the `role` command: Auto, Defense, Midfield or Offense; the bots take the roles the humans leave | 62 |
| `ig_botlibvars "ig_quad 1"` | CTF: bots sometimes go for the quad from what they saw (rough timing), alone or with others; the holder leads a push into their base | 67 |
| `ig_botlibvars "ig_doorround 1"` | Bots blocked by an open rotating door walk round its free end | 68 |
| `ig_botlibvars "ig_stack 1 ig_runnerarmed 1"` | CTF: only an armed bot runs for the flag; attackers take armor in their own half first (first 25 s of a life) | 69 |
| `ig_botlibvars "ig_fclock 1"` | CTF: a defender who sees the enemy carrier chases only him until one of them dies | 70 |
| `ig_botlibvars "ig_armrailfirst 1"` | CTF: once armed at its base, a bot takes the railgun trip before ammo top-ups and armor | 71 |
| `ig_botlibvars "ig_droppednow 1 ig_planwaterstall 1.5"` | Bots stop standing on a dropped flag's old spot and get unstuck in water (`ig_stilllog 1` logs standstills) | 72 |
| `ig_botlibvars "ig_planfcback 50 ig_fcdetour 100"` | CTF: the flag carrier takes no hook or item detour that leads away from home (`ig_fctrace 1` logs carriers) | 73 |
| `ig_botlibvars "ig_taskfocus 1"` | CTF: bots returning our flag keep after it, shooting on the way, and only stop to fight our carrier | 66 |
| `ig_botlibvars "ig_watersight 1"` | bots see through water only where the map makes its surface see-through (q2ctf1's pool is opaque) | 65 |
| `ig_botlibvars "ig_altroutes 3 ig_wayswho 1"` | CTF: the ways across the middle are found at map load (the water included on q2ctf1); a carrier picks its way home by the situation -- route time, enemies seen and mates killed on each way, mates already on it, a lean of its own | 63 |
| `ig_botlibvars "ig_rolehuman 1"` | CTF roles: a human's role (defense, middle, offense) is read from where it plays, and the bots fill the rest | 62 |
| `ig_botlibvars "ig_fcchase 1"` | CTF: a bot with a power weapon whose enemy carries our flag runs after it at near its speed, aiming and firing, with no item detours | 61 |
| `ig_botctf "..."` | CTF: the bots' brain switches, as `name value` pairs (the rows above and below that say `ig_botlibvars "..."` for a CTF switch go here when played); the server repo's `groups/ctf.cfg` sets the tested set. `ig_botlibvars` stays for tests and logs, pushed after it | -- |
| `ig_hudteam` | CTF (with `ig_hud`): the team roles panel, top right -- every player on your team with their role, and what a bot is doing for the team (runner, carrier, escort, cut off, return, wait, help D); `hudteam` turns it off for yourself | 74 |
| `ig_botlibvars "ig_fclockmid 0.5 ig_fclockone 1"` | CTF: the defender locked on to the enemy carrier chases it to the middle and no further; once it is out of our base only one defender chases, the other stays home | 75 |
| `ig_botlibvars "ig_calls 3"` | CTF: a bot that sees the enemy carrier calls it out in team chat, Threewave style (`FC near the blue Rocket Launcher`, `FC near the Yellow Armor in the red base`); its teammates use the call | 76 |
| `ig_botlibvars "ig_interceptors 2 ig_cutoffroute 1"` | CTF: while our flag is carried, the two armed bots best placed (never the flag runner, one attacker stays on their flag) head off the carrier at a spot on its route home | 77 |
| `ig_botlibvars "ig_raany 1"` | CTF bots: any bot close by that has seen the red armour up goes for it (up to 3 s off its way); a carrier only on its way home | 85 |
| `ig_botlibvars "ig_plandropland 1"` | Bot movement: the quick way down a drop -- off toward the landing spot, the hook at the floor there in the air, held to the floor | 83 |
| `ig_botlibvars "ig_fallprice 10"` | Bot navigation: drops priced at Quake 2's fall damage (0.1 s a point), not Quake III's much heavier penalty -- bots no longer treat a ledge with a small drop as a dead end | 82 |
| `ig_botlibvars "ig_quadarmed 1 ig_quadtime 1"` | CTF: the quad only for armed bots (power weapon or super shotgun) or a group run; quad runs may leave early to meet its return | 81 |
| `ig_chasemodes 1` | Chase camera modes for spectators outside OSP (`chasemode`, or the CTF menu's chase row): Smooth, Over-the-shoulder, In-eyes, Butt-cam, Classic last; the mouse orbits, forward/back zoom | 80 |
| `ig_botlibvars "ig_escortfirst 1 ig_escortahead 1 ig_escortjoin 15"` | CTF: helpers with our carrier -- the escort goes before item errands and meets the carrier ahead on its way home; a free armed bot joins it for 15 s | 79 |
| `ig_botlibvars "ig_runnerquad 1 ig_quadany 1"` | CTF: the quad for anyone on offense -- the holder may be the flag runner, the runner may fetch it, a carrier takes it on the way home when it is close | 78 |
| `hook_type lmctf`, `ig_hookvote "osp lmctf"` | Hook styles: LMCTF 6.0's hook (800 u/s, gravity while pulled, glide-in, no sky, its model, cable and sounds) beside OSP's; the vote menu's hook row picks Disabled / OSP / LMCTF. Bots use it too (they get the live hook speeds; within 13 u/s of what LMCTF's speed allows). Needs lmctf-hook.pak in the gamedir | 34 |
| `ig_drill` | Testing aid: one bot drills every hook-climb route (or one, over and over) and logs each try | 37 |
| `ig_lavarescue` | Lava, slime and pits put you back at a spawn point instead of killing you: no frag lost (Corkscrew's pit-fall recovery) | 33 |
| `ig_chasespeed` | A speedometer for chase cameras: the chased player's speed in small text under the "Chasing" line | 41 |
| `ig_chasebrain` | For testing: chasing a bot as a spectator shows what its brain is doing -- task > what it does instead right now, route step, planner move, weapon (off by default) | -- |
| `ig_botplan` | The bots' movement layer. Each think a bot tries a few moves a second ahead in Quake II's own movement (run, strafe-hop, slingshot to several anchors, climb, let go) and picks among the best. With it come strafe-jump chains that plan ahead and hop every landing, hook climbs that land in the middle and let go over the ledge, slingshots as often as the bot's hook affinity, pad slingshots, no circling on item pads and no bouncing forever on a jump pad (IG-28, 31, 32, 35, 36, 38, 42 folded in, ig-0.5). Without the hook it still strafe-jumps. Trial in CTF (IG-51): swims and hooks through water and up ladder shafts, grapples down drops, prices fall damage; it grapples a ceiling only over a real drop (`ig_plandropceilonly`, on; IG-59) | 40, 51, 59 |
| `ig_botnav` | The bots' map knowledge: they drop down lift shafts and hook back up out of them (IG-54), jump gaps instead of detouring round them, take the jump pads that throw you straight up with a hook from the top, and roam to fair spots on the floor instead of the water (IG-43, 44, 46 folded in, ig-0.5). Takes effect on the next map | 46 |

Measuring: `sv igstats` (per-player counters, per-hook and per-pad-flight lines) and `tools/igbench.py`
(seeded, frame-counted bot matches compared with confidence intervals).

### Branch `arsenal`: the weapons mod

A work in progress on its own branch: a weapons mod in which every gun is changed, a number key holds
a family of guns, and every gun has an alt-fire on the `+use` button. Thirteen guns are playable (keys 1,
2 and 4), with a crouch slide and a wall jump beside them. It is all behind `arsenal`, off by default,
so the branch with `arsenal 0` plays as `instagib` does. [`docs/arsenal.md`](docs/arsenal.md) has the
guns, the binds and the settings.
