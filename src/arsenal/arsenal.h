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
