/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/arsenal.h -- the weapons mod (branch `arsenal`).  Everything is off unless `arsenal 1`.
// Hooks in shared files are one line each and marked `// ARS:`.

bool ARS_Command(edict_t *ent, const char *cmd);   // g_cmds.c: slot keys, and the wheel while a key is held
void ARS_Hud(edict_t *ent);                         // p_view.c: the slot strip, after every stat is set
void ARS_Spawn(edict_t *ent);                       // p_client.c: `arsenal_giveall`, every gun for the test
void ARS_ClientClear(edict_t *ent);                 // p_client.c: a slot's next player starts clean

// shared inside src/arsenal/
bool ARS_Enabled(void);                             // `arsenal 1`
bool ARS_GunOn(const char *gun);                    // arsenal on and the gun not named in `arsenal_off`
int ARS_BlasterGauge(edict_t *ent, const char **label); // a gun's reading for the one gauge: 0..10 and a
int ARS_SawGauge(edict_t *ent, const char **label);     // label, -1 = nothing to show
int ARS_SaberGauge(edict_t *ent, const char **label);

// ars_saw.c
bool ARS_SawOwns(edict_t *ent);                     // p_weapon.c weapon_chainfist_fire: the stock melee is replaced
void ARS_SawStalled(edict_t *ent);                  // p_weapon.c Weapon_ChainFist_Frame: silent while stalled
void ARS_SawFrame(edict_t *ent);                    // once a server frame
void ARS_SawClear(edict_t *ent);

// ars_saber.c
void ARS_SaberThink(edict_t *ent);                  // p_weapon.c Weapon_Ionripper: the stand-in never fires
void ARS_SaberFrame(edict_t *ent);                  // once a server frame
void ARS_SaberClear(edict_t *ent);
void ARS_SaberPrecache(void);                       // g_spawn.c: a map starts
bool ARS_SaberCommand(edict_t *ent, const char *cmd);  // `sabercolor <name>`: picks the blade's colour, for tests
void ARS_SaberSpawn(edict_t *ent);                  // a new life: the blade's colour is picked again

// ars_flare.c -- the Riveter (the spike gun; first called the flare gun, its code keeps that name)
void ARS_FlareThink(edict_t *ent);                  // p_weapon.c Weapon_Phalanx: the stand-in never fires
void ARS_FlareFrame(edict_t *ent);                  // once a server frame
void ARS_FlareClear(edict_t *ent);
void ARS_FlarePrecache(void);                       // g_spawn.c: a map starts
bool ARS_FlareAmmo(edict_t *ent);                   // shells for a flare

// ars_status.c -- effects a hit leaves on a player, shared by every gun
enum { ARS_FIRE, ARS_POISON, ARS_COLD, ARS_SHOCK, ARS_FLASH, ARS_FUEL, ARS_STATUS_COUNT };
bool ARS_StatusOn(edict_t *ent, int kind);          // the effect is on the player now
void ARS_Afflict(edict_t *victim, edict_t *attacker, int kind);
void ARS_Flame(edict_t *f, vec3_t foot, bool small);    // one flame entity this frame, its foot at `foot`
void ARS_FlamePrecache(void);
int ARS_FireGlow(void);                             // a flame's light: a steady warm orange
void ARS_StatusFrame(edict_t *ent);                 // p_view.c: the end of each client's frame
void ARS_StatusMove(edict_t *ent, usercmd_t *ucmd); // p_client.c ClientThink: a cold player moves slower
void ARS_StatusClear(edict_t *ent);

// ars_blaster.c
bool ARS_BoltBounce(edict_t *self, edict_t *other, cplane_t *plane);   // g_weapon.c blaster_touch: wall bounce
void ARS_BlasterFrame(edict_t *ent);                // alt-fire on the +use button, once a server frame
void ARS_BlasterClear(edict_t *ent);
bool ARS_FireBolt(edict_t *ent, vec3_t start, vec3_t dir, int damage);  // p_weapon.c Blaster_Fire: the primary bolt
void ARS_BlasterThink(edict_t *ent);                // p_weapon.c Weapon_Blaster: the pair of bolts and its pause
void ARS_BlasterShot(edict_t *ent);                 // p_weapon.c Weapon_Blaster_Fire: counts the pair

// ars_select.c
int ARS_HudIdX(int x);     // g_stats.c sb_tourney_tail: the player ID line's place while arsenal is on
int ARS_HudIdY(int y);

// ars_hydra.c
bool ARS_HydraFire(edict_t *ent, vec3_t start, vec3_t forward, int damage, int kick);  // p_weapon.c weapon_shotgun_fire
void ARS_HydraFrame(edict_t *ent);                  // alt-fire (choke) on the +use button, once a server frame
int ARS_HydraGauge(edict_t *ent, const char **label);
void ARS_HydraClear(edict_t *ent);

// ars_flamer.c
void ARS_FlamerThink(edict_t *ent);                 // p_weapon.c Weapon_SuperShotgun: the stand-in never fires
void ARS_FlamerFrame(edict_t *ent);                 // once a server frame
void ARS_FlamerClear(edict_t *ent);
void ARS_FlamerPrecache(void);                      // g_spawn.c: a map starts
bool ARS_FlamerAmmo(edict_t *ent);                  // a cell for a puff
void ARS_FuelIgnite(vec3_t pos, float radius, edict_t *by);     // every flame of the mod: fuel near it lights

// ars_sweeper.c -- the Skeet Sweeper
void ARS_SweeperShell(edict_t *ent);                // ars_status.c: the clay shell on somebody it hit
void ARS_SweeperThink(edict_t *ent);                // p_weapon.c Weapon_ETF_Rifle: the stand-in never fires
void ARS_SweeperFrame(edict_t *ent);                // once a server frame
int ARS_SweeperGauge(edict_t *ent, const char **label);
void ARS_SweeperClear(edict_t *ent);
void ARS_SweeperPrecache(void);                     // g_spawn.c: a map starts
bool ARS_SweeperAmmo(edict_t *ent);                 // shells for a shot

// ars_slide.c -- the crouch slide (`arsenal_slide 1`)
void ARS_SlidePre(edict_t *ent, pmove_t *pm);       // p_client.c ClientThink: before a move command's pmove
void ARS_SlidePost(edict_t *ent);                   // and after its result was saved
void ARS_SlideClear(edict_t *ent);
bool ARS_Sliding(edict_t *ent);                     // p_view.c: no walking bob or footsteps in a slide
void ARS_SlideFrame(edict_t *ent);                  // once a server frame: the slide's sound starts and stops
bool ARS_SaberHolding(edict_t *ent);                // a person with the saber in hand
void ARS_WallJump(edict_t *ent, pmove_t *pm);       // ClientThink, before the pmove: a kick off a wall in the air
void ARS_SawRun(edict_t *ent, pmove_t *pm);         // ClientThink, before the pmove: the chainsaw's faster run
void ARS_Lightning(edict_t *to, edict_t *from, vec3_t end, vec3_t start);  // the tesla's lightning stroke
void ARS_ShockThink(edict_t *ent);                  // p_weapon.c Weapon_Disintegrator: the stand-in never fires
void ARS_ShockFrame(edict_t *ent);                  // once a server frame
void ARS_ShockTagFrame(edict_t *ent);               // ars_status.c: a tagged player crackles
int ARS_ShockGauge(edict_t *ent, const char **label);
void ARS_ShockClear(edict_t *ent);
void ARS_ShockPrecache(void);
bool ARS_ShockAmmo(edict_t *ent);
void ARS_AfflictShock(edict_t *victim, edict_t *attacker, float secs, float arc);   // the shock, longer and reaching farther
float ARS_ShockSlow(edict_t *ent);                  // ars_status.c: a staggered player's steps (1 = not staggered)

// ars_scrap.c -- the Scrapper (a candidate for key 2's fifth place)
void ARS_ScrapThink(edict_t *ent);                  // p_weapon.c Weapon_ProxLauncher: the stand-in never fires
void ARS_ScrapFrame(edict_t *ent);                  // once a server frame
int ARS_ScrapGauge(edict_t *ent, const char **label);
void ARS_ScrapClear(edict_t *ent);
void ARS_ScrapPrecache(void);
bool ARS_ScrapAmmo(edict_t *ent);

// ars_overburn.c -- Overburn, the shotgun that runs hot
void ARS_OverThink(edict_t *ent);                   // p_weapon.c Weapon_Chaingun: the stand-in never fires
void ARS_OverFrame(edict_t *ent);                   // once a server frame, whatever gun is in hand
void ARS_OverBurnFrame(edict_t *ent);               // ars_status.c: the pellets' burn, for everybody
float ARS_OverRun(edict_t *ent);                    // ars_saw.c ARS_SawRun: its faster run when warm (0 = none)
int ARS_OverGauge(edict_t *ent, const char **label);
void ARS_OverClear(edict_t *ent);
void ARS_OverPrecache(void);
bool ARS_OverAmmo(edict_t *ent);

// ars_spin.c -- the Spin-up (key 4)
void ARS_SpinThink(edict_t *ent);                   // p_weapon.c Weapon_Machinegun: the stand-in never fires
void ARS_SpinFrame(edict_t *ent);                   // once a server frame
float ARS_SpinSlow(edict_t *ent);                   // ars_status.c: its holder walks slower as it spins (1 = not slowed)
int ARS_SpinGauge(edict_t *ent, const char **label);
void ARS_SpinClear(edict_t *ent);
void ARS_SpinPrecache(void);                        // g_spawn.c: a map starts
bool ARS_SpinHolding(edict_t *ent);                 // ars_slide.c: no slide with the Spin-up in hand

// ars_nail.c -- the Nailgun (key 4)
void ARS_NailThink(edict_t *ent);                   // p_weapon.c Weapon_ArsNailgun: the gun's own item never fires as its model's gun
void ARS_NailFrame(edict_t *ent);                   // once a server frame
int ARS_NailGauge(edict_t *ent, const char **label);
void ARS_NailClear(edict_t *ent);
void ARS_NailPrecache(void);
bool ARS_NailAmmo(edict_t *ent);

// ars_vamp.c -- the vampire gun (key 4)
void ARS_VampThink(edict_t *ent);                   // p_weapon.c Weapon_ArsVampire
void ARS_VampFrame(edict_t *ent);                   // once a server frame
int ARS_VampGauge(edict_t *ent, const char **label);
void ARS_VampClear(edict_t *ent);
void ARS_VampPrecache(void);
