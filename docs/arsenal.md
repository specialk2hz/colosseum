# Arsenal: the weapons mod

Branch `arsenal`. A weapons mod for Quake II inside Colosseum: every gun is changed, a number key
holds a family of guns, and every gun has an alt-fire. It is work in progress and a personal
project; the guns below are playable drafts whose numbers change with play testing.

Everything is behind one switch, `arsenal`, which is off by default: with `arsenal 0` the library
is the `instagib` branch it was cut from. The code is in `src/arsenal/`; stock files get one-line
hooks marked `// ARS:`. Bots keep the stock guns.

## Turning it on

```
set arsenal 1
set arsenal_giveall 1    // optional, for testing: spawn with every gun and ammo
```

Deathmatch is what it is played in. `arsenal_off "chainsaw nailgun"` turns guns off by name (the
names are in the table below); a gun that is off behaves as stock and cannot be chosen.

## What a player needs

* **Alt-fire is the `+use` button.** It has no default key: `bind mouse2 +use`. A player who has
  never pressed it is told the bind on their first lives.
* **Default weapon binds work.** A number key (the stock `use Blaster` ... `use BFG10K`) brings up
  the gun last used on that key; the mouse wheel steps through the key's guns. `slot N`,
  `slotdown N` and `slotup N` are the mod's own commands for the same ([`commands.md`](commands.md)).
* **A client pack** for the mod's own models, sprites, sounds and gauge pictures. Without it the
  guns work but some of them are silent or unseen. It is built from the game folder with the tools
  in `tools/arsenal/` and is not part of this repository.

A strip on the HUD shows the key's guns, the gun in hand, and one shared gauge that every gun
reuses for its own meter (charge, heat, spin, nails).

## The guns so far

Most guns still borrow a stock weapon as their stand-in in the inventory, and the strip shows the
mod's names. Every stock weapon is now taken, so guns from the Nailgun on are items of their own,
at the end of the item list (`weapon_ars_*`), wearing a stock gun's models until they have theirs.

| Key | Gun | `arsenal_off` name | Fire | Alt-fire (`+use`) |
|---|---|---|---|---|
| 1 | Blaster | `blaster` | A burst of three bolts that bounce | Hold to charge a shockwave bolt: a blast jump, a shove |
| 1 | Saber | `saber` | A swing; a cut from behind is far heavier. Each life's blade colour has its own effect on a hit | A lunge through the target to behind them |
| 1 | Chainsaw | `chainsaw` | Held, it grinds what is in front and turns shots near the blade back along the aim; limited by heat | A dash |
| 1 | Riveter | `riveter` | A red-hot spike that sticks in a surface as a fire trap, or in a player | Bursts every spike |
| 2 | Hydra | `hydra` | A shotgun that grows by two barrels for each shot that hits and resets on a miss | Choke: hold to tighten the spread |
| 2 | Flamethrower | `flamethrower` | A stream of flame | Douse: sprays fuel that any fire lights, on players and as a slick on surfaces |
| 2 | Skeet Sweeper | `sweeper` | Explosive pellets, in pairs; far stronger on a target in the air | Skeet: throws players near the aimed spot straight up |
| 2 | Shock Scatter | `shock` | A fan of lightning arcs; a hit jumps on to players near the one hit | Overcharge: a long bolt, then a lightning strike where it ended |
| 2 | Scrapper | `scrapper` | Shards of hot metal that bounce | A slug that bursts into a storm of shards, on a second press or where it lands |
| 2 | Overburn | `overburn` | Bursts of two to four shots that burn; heat makes it stronger and its holder faster, and sets them alight at the top | Vent: dumps the heat as a ring of flame |
| 4 | Thrasher | `thrasher` | Held, it fires faster and straighter while its holder slows | Recoil ride: spends the spin as a stream whose recoil throws the holder backward |
| 4 | Vampire gun | `vampire` | A bullet stream whose hits give health back and fill a blood meter; a full meter pays a short quad damage | Blood price: the quad now, the missing meter paid from the holder's own health |
| 4 | Nailgun | `nailgun` | Fast nails that stay where they hit; the gun holds thirty and spends no ammunition | Recall: the nails fly home through whoever is in the way, and back into the gun |

Shared by the guns: fire, fuel, poison, cold and shock as conditions on a player
(`src/arsenal/ars_status.c`), with one entry point for anything that lights fuel.

## Movement

Two movement abilities came out of the same work. Both are test switches for now and are meant to
become things a player is granted.

* **The crouch slide**, `arsenal_slide 1`: [`arsenal-slide.md`](arsenal-slide.md) has how it plays
  and every setting.
* **The wall jump**, `arsenal_walljump` (`1`: with the saber in hand; `2`: everybody): in the air
  beside a wall, a fresh press of jump kicks along it.

## Settings

Every cvar is in [`cvars.md`](cvars.md) under `arsenal`: the switch, `arsenal_off`,
`arsenal_giveall`, `arsenal_cancel`, `arsenal_live`, and the slide's and wall jump's own.

## For whoever builds on it

* A new gun is an item of its own: an entry at the END of `itemlist` in `g_items.c` (so no item
  before it changes its number) and a weapon function in `p_weapon.c` that takes the fire button
  and runs the frames of the view model it wears (`Weapon_ArsNailgun` is the pattern).
* One file per gun, `src/arsenal/ars_<gun>.c`. A gun whose stock stand-in must not fire takes the
  fire button in a `Think` hook in the stand-in's weapon function and does its work once a server
  frame from `ARS_Hud` in `ars_select.c`.
* A gun is added in: the Makefile's `ARS_SRC`, `arsenal.h`, and in `ars_select.c` its key
  (`ars_slotguns`), its shown name, its `arsenal_off` name, the gauge chain, its ammunition check,
  and its frame and clear calls; plus a precache hook in `g_spawn.c`.
* A new `think` or `touch` function means regenerating `src/g_ptrs.c`; a new cvar means its row and
  the total in `cvars.md`.
* The tools in `tools/arsenal/` generate the mod's own models, sprites and pictures from the game's
  palette; each prints its own usage.
* Nothing here is seen by a test: `tools/playtest.sh` cannot fire a gun at a person. Each gun was
  checked by play, and its file says what is still a draft.
