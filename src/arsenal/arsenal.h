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
int ARS_Gauge(edict_t *ent, const char **label);    // the one gauge: 0..10 and a label, -1 = none

// ars_blaster.c
bool ARS_BoltBounce(edict_t *self, edict_t *other, cplane_t *plane);   // g_weapon.c blaster_touch: wall bounce
void ARS_BlasterFrame(edict_t *ent);                // alt-fire on the +use button, once a server frame
void ARS_BlasterClear(edict_t *ent);
bool ARS_FireBolt(edict_t *ent, vec3_t start, vec3_t dir, int damage);  // p_weapon.c Blaster_Fire: the primary bolt
void ARS_BlasterThink(edict_t *ent);                // p_weapon.c Weapon_Blaster: the pair of bolts and its pause
void ARS_BlasterShot(edict_t *ent);                 // p_weapon.c Weapon_Blaster_Fire: counts the pair
