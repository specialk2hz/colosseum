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
// g_weapon.c

#include "g_local.h"
#include "arsenal/arsenal.h" // ARS:
#include "tourney/osp_hooks.h"
#include "m_player.h"
#include "arena/arena.h"
#include "ig/ig.h" // IG:

static bool is_quad;
// RAFAEL
static bool is_quadfire;
static byte     is_silenced;

//PGM
static byte     damage_multiplier;
//PGM

static void weapon_grenade_fire(edict_t *ent, bool held);
// RAFAEL
static void weapon_trap_fire(edict_t *ent, bool held);

//========
//ROGUE
byte P_DamageModifier(edict_t *ent)
{
    is_quad = 0;
    damage_multiplier = 1;

    if (ent->client->quad_framenum > level.framenum) {
        damage_multiplier *= 4;
        is_quad = 1;

        // if we're quad and DF_NO_STACK_DOUBLE is on, return now.  Asked of
        // G_RogueDMFlag: under `ctf` the bit is DF_ARMOR_PROTECT.
        if (G_RogueDMFlag(DF_NO_STACK_DOUBLE))
            return damage_multiplier;
    }
    if (ent->client->double_framenum > level.framenum) {
        if ((deathmatch->value) || (damage_multiplier == 1)) {
            damage_multiplier *= 2;
            is_quad = 1;
        }
    }

    return damage_multiplier;
}
//ROGUE
//========

void P_ProjectSource(gclient_t *client, vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t result)
{
    vec3_t  _distance;

    VectorCopy(distance, _distance);
    if (client->pers.hand == LEFT_HANDED)
        _distance[1] *= -1;
    else if (client->pers.hand == CENTER_HANDED)
        _distance[1] = 0;
    G_ProjectSource(point, _distance, forward, right, result);
}

static void P_ProjectSource2(gclient_t *client, vec3_t point, vec3_t distance, vec3_t forward,
                             vec3_t right, vec3_t up, vec3_t result)
{
    vec3_t  _distance;

    VectorCopy(distance, _distance);
    if (client->pers.hand == LEFT_HANDED)
        _distance[1] *= -1;
    else if (client->pers.hand == CENTER_HANDED)
        _distance[1] = 0;
    G_ProjectSource2(point, _distance, forward, right, up, result);
}

/*
===============
PlayerNoise

Each player can have two noise objects associated with it:
a personal noise (jumping, pain, weapon firing), and a weapon
target noise (bullet wall impacts)

Monsters that don't directly see the player can move
to a noise in hopes of seeing the player from there.
===============
*/
void PlayerNoise(edict_t *who, vec3_t where, int type)
{
    edict_t     *noise;

    if (type == PNOISE_WEAPON) {
        IG_FightShot(who); // IG: shots by weapon in the igstats window (B1)
        if (who->client->silencer_shots) {
            who->client->silencer_shots--;
            return;
        }
    }

    if (deathmatch->value)
        return;

    if (who->flags & FL_NOTARGET)
        return;

    if (who->flags & FL_DISGUISED) {
        if (type == PNOISE_WEAPON) {
            level.disguise_violator = who;
            level.disguise_violation_framenum = level.framenum + 5;
        } else
            return;
    }

    if (!who->mynoise) {
        noise = G_Spawn();
        noise->classname = "player_noise";
        VectorSet(noise->mins, -8, -8, -8);
        VectorSet(noise->maxs, 8, 8, 8);
        noise->owner = who;
        noise->svflags = SVF_NOCLIENT;
        who->mynoise = noise;

        noise = G_Spawn();
        noise->classname = "player_noise";
        VectorSet(noise->mins, -8, -8, -8);
        VectorSet(noise->maxs, 8, 8, 8);
        noise->owner = who;
        noise->svflags = SVF_NOCLIENT;
        who->mynoise2 = noise;
    }

    if (type == PNOISE_SELF || type == PNOISE_WEAPON) {
        noise = who->mynoise;
        level.sound_entity = noise;
        level.sound_entity_framenum = level.framenum;
    } else { // type == PNOISE_IMPACT
        noise = who->mynoise2;
        level.sound2_entity = noise;
        level.sound2_entity_framenum = level.framenum;
    }

    VectorCopy(where, noise->s.origin);
    VectorSubtract(where, noise->maxs, noise->absmin);
    VectorAdd(where, noise->maxs, noise->absmax);
    noise->last_sound_framenum = level.framenum;
    gi.linkentity(noise);
}

bool Pickup_Weapon(edict_t *ent, edict_t *other)
{
    int         index;
    const gitem_t   *ammo;

    index = ITEM_INDEX(ent->item);

    if ((((int)(dmflags->value) & DF_WEAPONS_STAY) || coop->value)
        && other->client->pers.inventory[index]) {
        if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)))
            return false;   // leave the weapon for others to pickup
    }

    other->client->pers.inventory[index]++;

    if (!(ent->spawnflags & DROPPED_ITEM)) {
        // give them some ammo with it
        // Ground Zero's `if (ent->item->ammo)` is needed because its chainfist
        // has no ammo item, so the unguarded FindItem() dereferences NULL.
        // Xatrix's "no infinite ammo for the trap" exception is not carried:
        // it could never fire.  The Trap is `ammo_trap`, whose pickup is
        // Pickup_Ammo, so it never reaches this function, and the test
        // compared the pickup name against "ammo_trap" when the Trap's is
        // "Trap" -- a condition that was always true, which is Ground Zero's
        // and id's line.
        if (ent->item->ammo) {                                  // ROGUE
            ammo = FindItem(ent->item->ammo);
            if ((int)dmflags->value & DF_INFINITE_AMMO)
                Add_Ammo(other, ammo, 1000);
            else
                Add_Ammo(other, ammo, ammo->quantity);
        }

        if (!(ent->spawnflags & DROPPED_PLAYER_ITEM)) {
            if (deathmatch->value) {
                if ((int)(dmflags->value) & DF_WEAPONS_STAY)
                    ent->flags |= FL_RESPAWN;
                else
                    SetRespawn(ent, 30);
            }
            if (coop->value)
                ent->flags |= FL_RESPAWN;
        }
    }

    if (other->client->pers.weapon != ent->item &&
        (other->client->pers.inventory[index] == 1) &&
        (!deathmatch->value || other->client->pers.weapon == FindItem("blaster")))
        other->client->newweapon = ent->item;

    // Both are outside the auto-switch above in the donor too: a
    // weapon pickup ends `client_protect` spawn protection and is logged
    // whether or not it was the one that changed the weapon in hand.
    if (G_IsOspRuleset()) {
        other->client->resp.osp_r23c = 0;
        OSP_Stats_ItemPickup(ent->item->pickup_name, 0, other);
    }

    return true;
}

/*
===============
ChangeWeapon

The old weapon has been dropped all the way, so make the new one
current
===============
*/
void ChangeWeapon(edict_t *ent)
{
    int i;

    // Tourney's match-state sweeps reach here with `pers.weapon` NULL after
    // InitClientPersistant has taken the inventory away, and grenade_framenum
    // lives in the client rather than in `pers`, so it survives that: a
    // grenade cooked in the second before the match started dereferenced the
    // NULL weapon below.  With no weapon there is nothing left to throw.
    if (ent->client->grenade_framenum && !ent->client->pers.weapon)
        ent->client->grenade_framenum = 0;

    if (ent->client->grenade_framenum) {
        // The throw is this client's, and so is its damage factor.  The
        // statics are set by Think_Weapon only once it reaches a weaponthink,
        // and the death arm calls this first -- so a dying player's grenade
        // was multiplied by whichever client had thought last (id's bug).
        P_DamageModifier(ent);

        ent->client->grenade_framenum = level.framenum;
        ent->client->weapon_sound = 0;
        // Dispatched on the weapon in hand, because three weapons cook through
        // grenade_framenum and weapon_grenade_fire knows two of them: its
        // switch sends anything else to Ground Zero's fire_prox, so a Trap
        // held at death was thrown as a prox mine.  The Reckoning's own
        // ChangeWeapon reached fire_grenade2 for it -- a hand grenade going
        // off where the player died -- and the Trap's own fire does the same
        // thing in its own model: its timer is spent, so fire_trap explodes
        // it on the spot.
        if (ent->client->pers.weapon->tag == AMMO_TRAP)
            weapon_trap_fire(ent, false);
        else
            weapon_grenade_fire(ent, false);
        ent->client->grenade_framenum = 0;
    }

    ent->client->pers.lastweapon = ent->client->pers.weapon;
    ent->client->pers.weapon = ent->client->newweapon;
    ent->client->newweapon = NULL;
    ent->client->machinegun_shots = 0;

    // set visible model
    if (ent->s.modelindex == MODELINDEX_PLAYER) {
        if (ent->client->pers.weapon)
            i = ((ent->client->pers.weapon->weapmodel & 0xff) << 8);
        else
            i = 0;
        ent->s.skinnum = (ent - g_edicts - 1) | i;
    }

    if (ent->client->pers.weapon && ent->client->pers.weapon->ammo)
        ent->client->ammo_index = ITEM_INDEX(FindItem(ent->client->pers.weapon->ammo));
    else
        ent->client->ammo_index = 0;

    if (!ent->client->pers.weapon) {
        // dead
        ent->client->ps.gunindex = 0;
        return;
    }

    ent->client->weaponstate = WEAPON_ACTIVATING;
    ent->client->ps.gunframe = 0;
    // An observer is carrying this weapon and must not SEE it, which
    // is the donor's own condition on this line -- `resp.osp_r240` is 2 only
    // for a client PutClientInServer gave a body to.  Without it every weapon
    // change put the view model back on a tourney observer's screen, including
    // the ChangeWeapon that placement itself ends with.
    if (G_IsOspRuleset() && ent->client->resp.osp_r240 != 2)
        ent->client->ps.gunindex = 0;
    else
        ent->client->ps.gunindex = gi.modelindex(ent->client->pers.weapon->view_model);

    ent->client->anim_priority = ANIM_PAIN;
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->s.frame = FRAME_crpain1;
        ent->client->anim_end = FRAME_crpain4;
    } else {
        ent->s.frame = FRAME_pain301;
        ent->client->anim_end = FRAME_pain304;

    }
}

/*
=================
NoAmmoWeaponChange
=================
*/

// PMM - added rogue weapons to the list

/*
Three fixes and three refusals

The list is a descending preference: the first branch that matches is the weapon
a player out of ammo is switched to.  Xatrix's two entries were both dead, and
both are still dead in upstream q2pro's `src/xatrix/p_weapon.c`, so this is id's
own rather than the merge's -- but unlike the Ion Ripper knockback, which is
kept because its effect is a balance quirk, these two make a branch that cannot
fire.

  * `FindItem("ionrippergun")` matches NO pickup name.  The item is
    `weapon_boomer`, pickup name "Ionripper", so the lookup returned NULL and
    `newweapon` was set to NULL -- harmless only because the tail of this
    function always assigns the blaster afterwards, which is also why the
    Ionripper was never once selected here.  tools/itemnames.py is this defect
    made into a build check.
  * neither the phalanx nor the ionripper branch RETURNED, so even a correct
    name was immediately reconsidered and overwritten by the hyperblaster test
    below.  Adding the returns changes which weapon a player gets -- a phalanx
    now beats a hyperblaster, as the order here has always claimed -- and that
    is the point of fixing it.
  * the Prox Launcher is missing, and Ground Zero's own copy of this list omits
    it too.  It is a real IT_WEAPON with its own ammo, so it goes in beside its
    siblings.

Three that are deliberately not added, because each would be worse:

  * the CHAINFIST needs no ammo, which makes it tempting as the last resort --
    but the blaster needs none either and is strictly better at range, so
    forcing melee on a player who just ran dry is a downgrade.
  * the DISRUPTOR carries no IT_WEAPON bit at all under Ground Zero's own
    KILL_DISRUPTOR, so `give weapons` and the weapon-cycling keys already skip
    it; selecting it from here would be the one place in the tree that treats it
    as a weapon.
  * the TESLA and the TRAP are thrown devices that are their own ammunition, and
    baseq2's list omits hand grenades for exactly that reason.
*/
static void NoAmmoWeaponChange(edict_t *ent)
{
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("slugs"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("railgun"))]) {
        ent->client->newweapon = FindItem("railgun");
        return;
    }
    // RAFAEL
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("mag slug"))]
        && ent->client->pers.inventory[ITEM_INDEX(FindItem("phalanx"))]) {
        ent->client->newweapon = FindItem("phalanx");
        return;
    }
    // Tourney reorders id's chain: the chaingun and the super shotgun move up
    // ahead of the hyperblaster, with the donor's own ammo tests
    // (`port_osp:p_weapon.c` NoAmmoWeaponChange), so its order is railgun,
    // chaingun, super shotgun, hyperblaster, machinegun, shotgun, blaster.
    // The packs' weapons keep their places beside their siblings, which puts
    // the pair after the phalanx -- the railgun's slot -- and ahead of the
    // cells weapons.  The same two tests stay in id's place below for every
    // other ruleset; under tourney they are asked there a second time and
    // cannot match what they did not match here.
    if (G_IsOspRuleset()) {
        if (ent->client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
            &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("chaingun"))]) {
            ent->client->newweapon = FindItem("chaingun");
            return;
        }
        if (ent->client->pers.inventory[ITEM_INDEX(FindItem("shells"))] > 1
            &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("super shotgun"))]) {
            ent->client->newweapon = FindItem("super shotgun");
            return;
        }
    }
    // RAFAEL
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("cells"))]
        && ent->client->pers.inventory[ITEM_INDEX(FindItem("ionripper"))]) {
        ent->client->newweapon = FindItem("Ionripper");
        return;
    }

    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("cells"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("hyperblaster"))]) {
        ent->client->newweapon = FindItem("hyperblaster");
        return;
    }
    // ROGUE
    if ((ent->client->pers.inventory[ITEM_INDEX(FindItem("cells"))] >= 2)
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("Plasma Beam"))]) {
        ent->client->newweapon = FindItem("Plasma Beam");
        return;
    }
    // -ROGUE
    /*
    if ( ent->client->pers.inventory[ITEM_INDEX(FindItem("cells"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("hyperblaster"))] )
    {
        ent->client->newweapon = FindItem ("hyperblaster");
        return;
    }
    */
    // ROGUE
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("flechettes"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("etf rifle"))]) {
        ent->client->newweapon = FindItem("etf rifle");
        return;
    }
    // Beside its sibling, which is where Ground Zero's own list would
    // have put it if it had one.
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("prox"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("prox launcher"))]) {
        ent->client->newweapon = FindItem("prox launcher");
        return;
    }
    // -ROGUE
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("chaingun"))]) {
        ent->client->newweapon = FindItem("chaingun");
        return;
    }
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("machinegun"))]) {
        ent->client->newweapon = FindItem("machinegun");
        return;
    }
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("shells"))] > 1
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("super shotgun"))]) {
        ent->client->newweapon = FindItem("super shotgun");
        return;
    }
    if (ent->client->pers.inventory[ITEM_INDEX(FindItem("shells"))]
        &&  ent->client->pers.inventory[ITEM_INDEX(FindItem("shotgun"))]) {
        ent->client->newweapon = FindItem("shotgun");
        return;
    }
    ent->client->newweapon = FindItem("blaster");
}

/*
=================
Think_Weapon

Called by ClientBeginServerFrame and ClientThink
=================
*/
void Think_Weapon(edict_t *ent)
{
    // if just died, put the weapon away
    if (ent->health < 1) {
        ent->client->newweapon = NULL;
        ChangeWeapon(ent);
    }

    // call active weapon think routine
    if (ent->client->pers.weapon && ent->client->pers.weapon->weaponthink) {
        // ROGUE's P_DamageModifier() sets is_quad itself (Double Damage shares
        // the mechanism), which is why the donor comments out the direct
        // assignment.  Xatrix's is_quadfire is independent and is kept.
        P_DamageModifier(ent);                                  // ROGUE
        is_quadfire = (ent->client->quadfire_framenum > level.framenum);  // XATRIX
        if (ent->client->silencer_shots)
            is_silenced = MZ_SILENCED;
        else
            is_silenced = 0;
        ent->client->pers.weapon->weaponthink(ent);
    }
}

/*
================
Use_Weapon

Make the weapon ready if there is ammo
================
*/
void Use_Weapon(edict_t *ent, const gitem_t *item)
{
    int         ammo_index;
    const gitem_t   *ammo_item;

    // see if we're already using it
    if (item == ent->client->pers.weapon)
        return;

    // RA2's Grapple cannot be selected: its row has no `use`, so `use Grapple`
    // answered "Item is not usable" and the weapon keys passed over it.
    // Arena's hook is the offhand one (RA_HookThink), and give_ammo puts the
    // item in the inventory for that.  The merged row is Threewave's, which
    // CTF selects through here, so arena's refusal is here too -- silently,
    // because the weapon keys call this for every weapon they pass.
    if (G_Ruleset() == RULESET_ARENA &&
        Q_stricmp(item->pickup_name, "Grapple") == 0)
        return;

    if (item->ammo && !g_select_empty->value && !(item->flags & IT_AMMO)) {
        ammo_item = FindItem(item->ammo);
        ammo_index = ITEM_INDEX(ammo_item);

        if (!ent->client->pers.inventory[ammo_index]) {
            gi.cprintf(ent, PRINT_HIGH, "No %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
            return;
        }

        if (ent->client->pers.inventory[ammo_index] < item->quantity) {
            gi.cprintf(ent, PRINT_HIGH, "Not enough %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
            return;
        }
    }

    // change to this weapon when down
    ent->client->newweapon = item;
}

// RAFAEL 14-APR-98
void Use_Weapon2(edict_t *ent, const gitem_t *item)
{
    int         ammo_index;
    const gitem_t   *ammo_item;
    const gitem_t   *nextitem;
    int         index;

    if (strcmp(item->pickup_name, "HyperBlaster") == 0) {
        if (item == ent->client->pers.weapon) {
            item = FindItem("Ionripper");
            index = ITEM_INDEX(item);
            if (!ent->client->pers.inventory[index]) {
                item = FindItem("HyperBlaster");
            }
        }
    }

    else if (strcmp(item->pickup_name, "Railgun") == 0) {
        ammo_item = FindItem(item->ammo);
        ammo_index = ITEM_INDEX(ammo_item);
        if (!ent->client->pers.inventory[ammo_index]) {
            nextitem = FindItem("Phalanx");
            ammo_item = FindItem(nextitem->ammo);
            ammo_index = ITEM_INDEX(ammo_item);
            if (ent->client->pers.inventory[ammo_index]) {
                item = FindItem("Phalanx");
                index = ITEM_INDEX(item);
                if (!ent->client->pers.inventory[index]) {
                    item = FindItem("Railgun");
                }
            }
        } else if (item == ent->client->pers.weapon) {
            item = FindItem("Phalanx");
            index = ITEM_INDEX(item);
            if (!ent->client->pers.inventory[index]) {
                item = FindItem("Railgun");
            }
        }

    }

    // see if we're already using it
    if (item == ent->client->pers.weapon)
        return;

    if (item->ammo) {
        ammo_item = FindItem(item->ammo);
        ammo_index = ITEM_INDEX(ammo_item);
        if (!ent->client->pers.inventory[ammo_index] && !g_select_empty->value) {
            gi.cprintf(ent, PRINT_HIGH, "No %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
            return;
        }
    }

    // change to this weapon when down
    ent->client->newweapon = item;

}
// END 14-APR-98

/*
================
Drop_Weapon
================
*/
void Drop_Weapon(edict_t *ent, const gitem_t *item)
{
    int     index;

    if ((int)(dmflags->value) & DF_WEAPONS_STAY)
        return;

    index = ITEM_INDEX(item);
    // see if we're already using it
    if (((item == ent->client->pers.weapon) || (item == ent->client->newweapon)) && (ent->client->pers.inventory[index] == 1)) {
        gi.cprintf(ent, PRINT_HIGH, "Can't drop current weapon\n");
        return;
    }

    Drop_Item(ent, item);
    ent->client->pers.inventory[index]--;
}

/*
================
Weapon_Generic

A generic function to handle the basics of weapon thinking
================
*/
#define FRAME_FIRE_FIRST        (FRAME_ACTIVATE_LAST + 1)
#define FRAME_IDLE_FIRST        (FRAME_FIRE_LAST + 1)
#define FRAME_DEACTIVATE_FIRST  (FRAME_IDLE_LAST + 1)

// Threewave splits Weapon_Generic in two: the body keeps the name
// Weapon_Generic2 and a new Weapon_Generic wraps it to run the frame a second
// time under the haste tech.  Kept as the donor has it -- the wrapper is a
// no-op in every other ruleset, because CTFApplyHaste() is.
static void Weapon_Generic2(edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, const int *pause_frames, const int *fire_frames, void (*fire)(edict_t *ent))
{
    int     n;

    // RA2: a player who is not fighting has no weapon animation to run -- it is
    // waiting in the queue or watching.  fightstate is 0 for every client under
    // every other ruleset, so the test is the ruleset's.
    if (G_Ruleset() == RULESET_ARENA && ent->client &&
        ent->client->resp.fightstate != FIGHT_ALIVE)
        return;

    // VWep animations screw up corpses
    //
    // The spine's guard, beside RA2's test and not replaced by it: RA2, CTF,
    // Ground Zero, tourney and gladq2_src all keep it, and the merge had taken
    // Xatrix's copy of this function, which is the one donor without it.  Its
    // non-player-model half is what keeps the weapon still for a living
    // client with no body on screen, which Ground Zero's hunter sphere makes
    // of its owner (FL_SAM_RAIMI, modelindex 0); a dead client reaches no
    // weaponthink anyway, because Think_Weapon's death arm takes the weapon
    // away first.
    if (ent->deadflag || ent->s.modelindex != MODELINDEX_PLAYER)
        return;

    if (ent->client->weaponstate == WEAPON_DROPPING) {
        if (ent->client->ps.gunframe == FRAME_DEACTIVATE_LAST) {
            ChangeWeapon(ent);
            return;
        } else if ((FRAME_DEACTIVATE_LAST - ent->client->ps.gunframe) == 4) {
            ent->client->anim_priority = ANIM_REVERSE;
            if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
                ent->s.frame = FRAME_crpain4 + 1;
                ent->client->anim_end = FRAME_crpain1;
            } else {
                ent->s.frame = FRAME_pain304 + 1;
                ent->client->anim_end = FRAME_pain301;

            }
        }

        // Tourney's `client_fastweap`: three frames of the lower animation per
        // server frame instead of one, so a weapon change costs a third of the
        // time without skipping the animation the way `instantweap` does.  The
        // clamp is the donor's -- overshooting FRAME_DEACTIVATE_LAST would run
        // the state machine past its own end.
        if (G_IsOspRuleset() && (int)client_fastweap->value) {
            ent->client->ps.gunframe += 3;
            if (ent->client->ps.gunframe > FRAME_DEACTIVATE_LAST)
                ent->client->ps.gunframe = FRAME_DEACTIVATE_LAST;
        } else {
            ent->client->ps.gunframe++;
        }
        return;
    }

    if (ent->client->weaponstate == WEAPON_ACTIVATING) {
        // No raise animation.  Threewave spells it `instantweap`; RA2 spells
        // it `fastswitch` and makes it a per-arena setting, `ra_fastswitch`.
        // One concept, one owner at a time, and each read is gated on the
        // ruleset that owns it: `instantweap` is REGISTERED for every ruleset
        // only because CTFInit runs for every ruleset and a null cvar pointer
        // is what that fixed, so reading it ungated handed a deathmatch or
        // campaign server Threewave's weapon switch the moment an operator set
        // the cvar it also advertised to them.
        if (ent->client->ps.gunframe == FRAME_ACTIVATE_LAST ||
            (G_Ruleset() == RULESET_CTF && instantweap->value) ||
            (G_Ruleset() == RULESET_ARENA &&
             arenas[ent->client->resp.context].fastswitch)) {
            ent->client->weaponstate = WEAPON_READY;
            ent->client->ps.gunframe = FRAME_IDLE_FIRST;
            return;
        }

        // The raise half of `client_fastweap`, same shape as the lower above.
        if (G_IsOspRuleset() && (int)client_fastweap->value) {
            ent->client->ps.gunframe += 3;
            if (ent->client->ps.gunframe > FRAME_ACTIVATE_LAST)
                ent->client->ps.gunframe = FRAME_ACTIVATE_LAST;
        } else {
            ent->client->ps.gunframe++;
        }
        return;
    }

    if ((ent->client->newweapon) && (ent->client->weaponstate != WEAPON_FIRING)) {
        ent->client->weaponstate = WEAPON_DROPPING;
        if (G_Ruleset() == RULESET_CTF && instantweap->value) {
            ChangeWeapon(ent);
            return;
        }
        // And no LOWER animation either, which is the other half of
        // `fastswitch` and had been left out -- only the raise above was
        // carried, so a switch under arena still paid the full deactivate
        // sequence and was slower than 1999 by it.  `arena.cfg` ships
        // `fastswitch: 1` as its global default, so that was every switch in
        // every arena.
        //
        // The donor's shape, not Threewave's: it seeks to the LAST deactivate
        // frame rather than calling ChangeWeapon here, so the drop still costs
        // one think -- the WEAPON_DROPPING arm at the top of this function is
        // what completes it on the next frame.  `instantweap` above is the
        // zero-frame version and stays a separate answer to a separate cvar.
        if (G_Ruleset() == RULESET_ARENA &&
            arenas[ent->client->resp.context].fastswitch)
            ent->client->ps.gunframe = FRAME_DEACTIVATE_LAST;
        else
            ent->client->ps.gunframe = FRAME_DEACTIVATE_FIRST;

        if ((FRAME_DEACTIVATE_LAST - FRAME_DEACTIVATE_FIRST) < 4) {
            ent->client->anim_priority = ANIM_REVERSE;
            if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
                ent->s.frame = FRAME_crpain4 + 1;
                ent->client->anim_end = FRAME_crpain1;
            } else {
                ent->s.frame = FRAME_pain304 + 1;
                ent->client->anim_end = FRAME_pain301;

            }
        }
        return;
    }

    if (ent->client->weaponstate == WEAPON_READY) {
        if (((ent->client->latched_buttons | ent->client->buttons) & BUTTON_ATTACK)) {
            ent->client->latched_buttons &= ~BUTTON_ATTACK;
            if ((!ent->client->ammo_index) ||
                (ent->client->pers.inventory[ent->client->ammo_index] >= ent->client->pers.weapon->quantity)) {
                ent->client->ps.gunframe = FRAME_FIRE_FIRST;
                ent->client->weaponstate = WEAPON_FIRING;

                // start the animation
                ent->client->anim_priority = ANIM_ATTACK;
                if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
                    ent->s.frame = FRAME_crattak1 - 1;
                    ent->client->anim_end = FRAME_crattak9;
                } else {
                    ent->s.frame = FRAME_attack1 - 1;
                    ent->client->anim_end = FRAME_attack8;
                }
            } else {
                if (level.framenum >= ent->pain_debounce_framenum) {
                    gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
                    ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
                }
                NoAmmoWeaponChange(ent);
            }
        } else {
            if (ent->client->ps.gunframe == FRAME_IDLE_LAST) {
                ent->client->ps.gunframe = FRAME_IDLE_FIRST;
                return;
            }

            if (pause_frames) {
                for (n = 0; pause_frames[n]; n++) {
                    if (ent->client->ps.gunframe == pause_frames[n]) {
                        if (Q_rand() & 15)
                            return;
                    }
                }
            }

            ent->client->ps.gunframe++;
            return;
        }
    }

    if (ent->client->weaponstate == WEAPON_FIRING) {
        for (n = 0; fire_frames[n]; n++) {
            if (ent->client->ps.gunframe == fire_frames[n]) {
                // FIXME - double should use different sound
                //
                // Three powerup sounds, one channel.  CTF's strength tech wins
                // over baseq2's quad and Ground Zero's double: it is the only
                // one of the three that is also a damage *multiplier* the
                // opponent has to hear about.  All three are no-ops without
                // their powerup, so the chain reads the same in every ruleset.
                if (!CTFApplyStrengthSound(ent)) {
                    if (ent->client->quad_framenum > level.framenum)
                        gi.sound(ent, CHAN_ITEM, gi.soundindex("items/damage3.wav"), 1, ATTN_NORM, 0);
                    else if (ent->client->double_framenum > level.framenum)
                        gi.sound(ent, CHAN_ITEM, gi.soundindex("misc/ddamage3.wav"), 1, ATTN_NORM, 0);
                    // Tourney's strength rune is the fourth claimant on the same
                    // channel and takes the same place in the chain as CTF's
                    // tech: after quad, because it is the rarer thing to hear.
                    else if (G_IsOspRuleset() &&
                             (rune_stat & RUNE_STRENGTH))
                        OSP_runesApplyStrengthSound(ent);
                }
                CTFApplyHasteSound(ent);
                if (G_IsOspRuleset() && (rune_stat & RUNE_HASTE))
                    OSP_runesApplyHasteSound(ent);

                fire(ent);
                break;
            }
        }

        if (!fire_frames[n])
            ent->client->ps.gunframe++;

        if (ent->client->ps.gunframe == FRAME_IDLE_FIRST + 1)
            ent->client->weaponstate = WEAPON_READY;
    }
}

// CTF's haste tech runs the weapon frame twice, and the grapple runs twice
// whenever it is not mid-fire so that it retracts at full speed.  Both are
// false in every other ruleset, so this wrapper costs one predicate call.
//
// One fix.  Threewave dereferences `pers.weapon->pickup_name` unguarded here.
// pers.weapon is NULL for a client between InitClientPersistant and its first
// ChangeWeapon, and for one that has just dropped its last weapon -- and this
// runs from Think_Weapon, which ClientBeginServerFrame calls for every live
// client every frame.  It is a null dereference rather than wrong behaviour, so
// a donor's own feature does not protect it, following the precedent from
// Ground Zero.
void Weapon_Generic(edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, const int *pause_frames, const int *fire_frames, void (*fire)(edict_t *ent))
{
    int oldstate = ent->client->weaponstate;
    bool grapple;

    Weapon_Generic2(ent, FRAME_ACTIVATE_LAST, FRAME_FIRE_LAST,
                    FRAME_IDLE_LAST, FRAME_DEACTIVATE_LAST, pause_frames,
                    fire_frames, fire);

    grapple = ent->client->pers.weapon &&
              Q_stricmp(ent->client->pers.weapon->pickup_name, "Grapple") == 0;

    // holding the grapple: one frame per server frame, no double-step
    if (grapple && ent->client->weaponstate == WEAPON_FIRING)
        return;

    // Tourney's haste rune is the same concept as Threewave's haste tech and
    // shares this one implementation: run the state machine a
    // second time in the same frame, but only if the first pass left the state
    // alone -- which doubles the rate of whatever the weapon was doing rather
    // than skipping it ahead.  Each predicate is a no-op in a ruleset that does
    // not have its pickup.
    if ((CTFApplyHaste(ent) || grapple ||
         (G_IsOspRuleset() && (rune_stat & RUNE_HASTE) &&
          OSP_runesHasHaste(ent)))
        && oldstate == ent->client->weaponstate) {
        Weapon_Generic2(ent, FRAME_ACTIVATE_LAST, FRAME_FIRE_LAST,
                        FRAME_IDLE_LAST, FRAME_DEACTIVATE_LAST, pause_frames,
                        fire_frames, fire);
    }
}

/*
======================================================================

GRENADE

======================================================================
*/

#define GRENADE_TIMER       3.0f
#define GRENADE_MINSPEED    400
#define GRENADE_MAXSPEED    800

static void weapon_grenade_fire(edict_t *ent, bool held)
{
    vec3_t  offset;
    vec3_t  forward, right, up;
    vec3_t  start;
    int     damage = 125;
    float   timer;
    int     speed;
    float   radius;
    bool    id_throw;

    radius = damage + 40;
    if (is_quad)
//      damage *= 4;
        damage *= damage_multiplier;        // PGM

    // Where the throw leaves the hand.  Ground Zero moved it for every
    // thrown weapon -- (2, 6, -14) along the view's own axes, the tesla lower
    // still -- where id threw the hand grenade from (8, 8, -8) with a
    // vertical drop.  The tesla and the prox are Ground Zero's own and keep its
    // origin; id's grenade takes it only where the rogue layer is on, which is
    // the merge rule with id's line as the fallback arm.  A player weapon, so
    // the server's layer selects rather than an entity's latch.
    id_throw = ent->client->pers.weapon->tag == AMMO_GRENADES &&
               !G_LayerEnabled(LAYER_ROGUE);

    AngleVectors(ent->client->v_angle, forward, right, up);
    if (ent->client->pers.weapon->tag == AMMO_TESLA) {
//      VectorSet(offset, 0, -12, ent->viewheight-26);
        VectorSet(offset, 0, -4, ent->viewheight - 22);
    } else if (id_throw) {
        VectorSet(offset, 8, 8, ent->viewheight - 8);
    } else {
//      VectorSet(offset, 8, 8, ent->viewheight-8);
        VectorSet(offset, 2, 6, ent->viewheight - 14);
    }
    if (id_throw)
        P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);
    else
        P_ProjectSource2(ent->client, ent->s.origin, offset, forward, right, up, start);

    timer = (ent->client->grenade_framenum - level.framenum) * FRAMETIME;
    speed = GRENADE_MINSPEED + (GRENADE_TIMER - timer) * ((GRENADE_MAXSPEED - GRENADE_MINSPEED) / GRENADE_TIMER);
    if (speed > GRENADE_MAXSPEED)
        speed = GRENADE_MAXSPEED;

//  fire_grenade2 (ent, start, forward, damage, speed, timer, radius, held);

// ============
// PGM
    switch (ent->client->pers.weapon->tag) {
    case AMMO_GRENADES:
        fire_grenade2(ent, start, forward, damage, speed, timer, radius, held);
        break;
    case AMMO_TESLA:
        fire_tesla(ent, start, forward, damage_multiplier, speed);
        break;
    default:
        fire_prox(ent, start, forward, damage_multiplier, speed);
        break;
    }
// PGM
// ============

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;

    ent->client->grenade_framenum = level.framenum + 1.0f * BASE_FRAMERATE;

    // VWep animations screw up corpses -- the spine's, restored with the one
    // in Weapon_Generic2.
    if (ent->deadflag || ent->s.modelindex != MODELINDEX_PLAYER)
        return;

    if (ent->health <= 0)
        return;

    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->client->anim_priority = ANIM_ATTACK;
        ent->s.frame = FRAME_crattak1 - 1;
        ent->client->anim_end = FRAME_crattak3;
    } else {
        ent->client->anim_priority = ANIM_REVERSE;
        ent->s.frame = FRAME_wave08;
        ent->client->anim_end = FRAME_wave01;
    }
}
/*
void Weapon_Grenade (edict_t *ent)
{
    if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY))
    {
        ChangeWeapon (ent);
        return;
    }

    if (ent->client->weaponstate == WEAPON_ACTIVATING)
    {
        ent->client->weaponstate = WEAPON_READY;
        ent->client->ps.gunframe = 16;
        return;
    }

    if (ent->client->weaponstate == WEAPON_READY)
    {
        if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK) )
        {
            ent->client->latched_buttons &= ~BUTTON_ATTACK;
            if (ent->client->pers.inventory[ent->client->ammo_index])
            {
                ent->client->ps.gunframe = 1;
                ent->client->weaponstate = WEAPON_FIRING;
                ent->client->grenade_framenum = 0;
            }
            else
            {
                if (level.framenum >= ent->pain_debounce_framenum)
                {
                    gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
                    ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
                }
                NoAmmoWeaponChange (ent);
            }
            return;
        }

        if ((ent->client->ps.gunframe == 29) || (ent->client->ps.gunframe == 34) || (ent->client->ps.gunframe == 39) || (ent->client->ps.gunframe == 48))
        {
            if (Q_rand()&15)
                return;
        }

        if (++ent->client->ps.gunframe > 48)
            ent->client->ps.gunframe = 16;
        return;
    }

    if (ent->client->weaponstate == WEAPON_FIRING)
    {
        if (ent->client->ps.gunframe == 5)
            gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);

        if (ent->client->ps.gunframe == 11)
        {
            if (!ent->client->grenade_framenum)
            {
                ent->client->grenade_framenum = level.framenum + (GRENADE_TIMER + 0.2) * BASE_FRAMERATE;
                ent->client->weapon_sound = gi.soundindex("weapons/hgrenc1b.wav");
            }

            // they waited too long, detonate it in their hand
            if (!ent->client->grenade_blew_up && level.framenum >= ent->client->grenade_framenum)
            {
                ent->client->weapon_sound = 0;
                weapon_grenade_fire (ent, true);
                ent->client->grenade_blew_up = true;
            }

            if (ent->client->buttons & BUTTON_ATTACK)
                return;

            if (ent->client->grenade_blew_up)
            {
                if (level.framenum >= ent->client->grenade_framenum)
                {
                    ent->client->ps.gunframe = 15;
                    ent->client->grenade_blew_up = false;
                }
                else
                {
                    return;
                }
            }
        }

        if (ent->client->ps.gunframe == 12)
        {
            ent->client->weapon_sound = 0;
            weapon_grenade_fire (ent, false);
        }

        if ((ent->client->ps.gunframe == 15) && (level.framenum < ent->client->grenade_framenum))
            return;

        ent->client->ps.gunframe++;

        if (ent->client->ps.gunframe == 16)
        {
            ent->client->grenade_framenum = 0;
            ent->client->weaponstate = WEAPON_READY;
        }
    }
}
*/

#define FRAME_IDLE_FIRST        (FRAME_FIRE_LAST + 1)

//void Weapon_Generic (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent))
//                                  15                      48                      5                       11                  12              29,34,39,48
void Throw_Generic(edict_t *ent, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_THROW_SOUND,
                   int FRAME_THROW_HOLD, int FRAME_THROW_FIRE, int *pause_frames, int EXPLODE,
                   void (*fire)(edict_t *ent, bool held))
{
    int n;

    if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY)) {
        ChangeWeapon(ent);
        return;
    }

    if (ent->client->weaponstate == WEAPON_ACTIVATING) {
        ent->client->weaponstate = WEAPON_READY;
        ent->client->ps.gunframe = FRAME_IDLE_FIRST;
        return;
    }

    if (ent->client->weaponstate == WEAPON_READY) {
        if (((ent->client->latched_buttons | ent->client->buttons) & BUTTON_ATTACK)) {
            ent->client->latched_buttons &= ~BUTTON_ATTACK;
            if (ent->client->pers.inventory[ent->client->ammo_index]) {
                ent->client->ps.gunframe = 1;
                ent->client->weaponstate = WEAPON_FIRING;
                ent->client->grenade_framenum = 0;
            } else {
                if (level.framenum >= ent->pain_debounce_framenum) {
                    gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
                    ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
                }
                NoAmmoWeaponChange(ent);
            }
            return;
        }

        if (ent->client->ps.gunframe == FRAME_IDLE_LAST) {
            ent->client->ps.gunframe = FRAME_IDLE_FIRST;
            return;
        }

        if (pause_frames) {
            for (n = 0; pause_frames[n]; n++) {
                if (ent->client->ps.gunframe == pause_frames[n]) {
                    if (Q_rand() & 15)
                        return;
                }
            }
        }

        ent->client->ps.gunframe++;
        return;
    }

    if (ent->client->weaponstate == WEAPON_FIRING) {
        if (ent->client->ps.gunframe == FRAME_THROW_SOUND)
            gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);

        if (ent->client->ps.gunframe == FRAME_THROW_HOLD) {
            if (!ent->client->grenade_framenum) {
                ent->client->grenade_framenum = level.framenum + (GRENADE_TIMER + 0.2f) * BASE_FRAMERATE;
                switch (ent->client->pers.weapon->tag) {
                case AMMO_GRENADES:
                    ent->client->weapon_sound = gi.soundindex("weapons/hgrenc1b.wav");
                    break;
                }
            }

            // they waited too long, detonate it in their hand
            if (EXPLODE && !ent->client->grenade_blew_up && level.framenum >= ent->client->grenade_framenum) {
                ent->client->weapon_sound = 0;
                fire(ent, true);
                ent->client->grenade_blew_up = true;
            }

            if (ent->client->buttons & BUTTON_ATTACK)
                return;

            if (ent->client->grenade_blew_up) {
                if (level.framenum >= ent->client->grenade_framenum) {
                    ent->client->ps.gunframe = FRAME_FIRE_LAST;
                    ent->client->grenade_blew_up = false;
                } else {
                    return;
                }
            }
        }

        if (ent->client->ps.gunframe == FRAME_THROW_FIRE) {
            ent->client->weapon_sound = 0;
            // `false`: this is the throw, and `held` means the grenade went off
            // in the hand.  Ground Zero passes `true` here, which marks every
            // thrown hand grenade spawnflags 3 and kills with
            // MOD_HELD_GRENADE -- "feels X's pain", "tried to put the pin
            // back in" -- and its own tesla and prox ignore the flag, so the
            // grenade is the only thing it reached.  id, the Reckoning, CTF,
            // RA2 and tourney all pass `false`.
            fire(ent, false);
        }

        if ((ent->client->ps.gunframe == FRAME_FIRE_LAST) && (level.framenum < ent->client->grenade_framenum))
            return;

        ent->client->ps.gunframe++;

        if (ent->client->ps.gunframe == FRAME_IDLE_FIRST) {
            ent->client->grenade_framenum = 0;
            ent->client->weaponstate = WEAPON_READY;
        }
    }
}

//void Throw_Generic (edict_t *ent, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_THROW_SOUND,
//                      int FRAME_THROW_HOLD, int FRAME_THROW_FIRE, int *pause_frames,
//                      int EXPLOSION_TIME, void (*fire)(edict_t *ent))

void Weapon_Grenade(edict_t *ent)
{
    static int  pause_frames[]  = {29, 34, 39, 48, 0};

    Throw_Generic(ent, 15, 48, 5, 11, 12, pause_frames, GRENADE_TIMER, weapon_grenade_fire);
}

void Weapon_Prox(edict_t *ent)
{
    static int  pause_frames[]  = {22, 29, 0};

    Throw_Generic(ent, 7, 27, 99, 2, 4, pause_frames, 0, weapon_grenade_fire);
}

void Weapon_Tesla(edict_t *ent)
{
    static int  pause_frames[]  = {21, 0};

    if ((ent->client->ps.gunframe > 1) && (ent->client->ps.gunframe < 9)) {
        ent->client->ps.gunindex = gi.modelindex("models/weapons/v_tesla2/tris.md2");
    } else {
        ent->client->ps.gunindex = gi.modelindex("models/weapons/v_tesla/tris.md2");
    }

    Throw_Generic(ent, 8, 32, 99, 1, 2, pause_frames, 0, weapon_grenade_fire);
}

/*
======================================================================

GRENADE LAUNCHER

======================================================================
*/

static void weapon_grenadelauncher_fire(edict_t *ent)
{
    vec3_t  offset;
    vec3_t  forward, right;
    vec3_t  start;
//  int     damage = 120;
    int     damage;         // PGM
    float   radius;

// =====
// PGM
    switch (ent->client->pers.weapon->tag) {
    case AMMO_PROX:
        damage = 90;
        break;
    default:
        damage = 120;
        break;
    }
// PGM
// =====

    radius = damage + 40;
    if (is_quad)
//      damage *= 4;
        damage *= damage_multiplier;        //pgm

    VectorSet(offset, 8, 8, ent->viewheight - 8);
    AngleVectors(ent->client->v_angle, forward, right, NULL);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -1;

//  fire_grenade (ent, start, forward, damage, 600, 2.5, radius);
// =====
// PGM
    switch (ent->client->pers.weapon->tag) {
    case AMMO_PROX:
        fire_prox(ent, start, forward, damage_multiplier, 600);
        break;
    default:
        fire_grenade(ent, start, forward, damage, 600, 2.5f, radius);
        break;
    }
// PGM
// =====

    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_GRENADE | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_GrenadeLauncher(edict_t *ent)
{
    static const int pause_frames[] = {34, 51, 59, 0};
    static const int fire_frames[]  = {6, 0};

    Weapon_Generic(ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);

}

//==========
//PGM
void Weapon_ProxLauncher(edict_t *ent)
{
    static int      pause_frames[]  = {34, 51, 59, 0};
    static int      fire_frames[]   = {6, 0};

    ARS_ScrapThink(ent);    // ARS: as the Scrapper's stand-in the Prox Launcher never fires (arsenal)
    Weapon_Generic(ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);

    // The Reckoning's Quad Fire is a second pass through Weapon_Generic, which
    // each of id's and the Reckoning's fired weapons makes, and Ground Zero's
    // five were written without it: with both layers on, a Quad Fire carrier
    // fired them at the normal rate.  The disruptor makes the same second
    // call; the chainfist, the ETF rifle and the plasma beam run their whole
    // frame twice, for the reason Weapon_ChainFist gives.
    if (is_quadfire)
        Weapon_Generic(ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
}
//PGM
//==========

/*
======================================================================

ROCKET

======================================================================
*/

static void Weapon_RocketLauncher_Fire(edict_t *ent)
{
    vec3_t  offset, start;
    vec3_t  forward, right;
    int     damage;
    float   damage_radius;
    int     radius_damage;
    // `rocket_speed` is a per-arena setting out of arena.cfg -- parsed
    // by maploop.c, stored in arenas[n], asserted at a fixed struct index in
    // arena.h -- and nothing read it: this call passed baseq2's literal 650, so
    // a server that set the key got nothing and had no way to tell.  The
    // shipped file does not set it and the parser's own default is 650, which
    // is why every test agreed with a broken read.
    int     speed = 650;

    damage = 100 + (int)(random() * 20.0f);
    radius_damage = 120;
    damage_radius = 120;
    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      radius_damage *= 4;
        radius_damage *= damage_multiplier;
//PGM
    }

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -1;

    if (G_Ruleset() == RULESET_ARENA &&
        arenas[ent->client->resp.context].rocket_speed > 0)
        speed = arenas[ent->client->resp.context].rocket_speed;

    VectorSet(offset, 8, 8, ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);
    fire_rocket(ent, start, forward, damage, speed, damage_radius, radius_damage);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_ROCKET | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_RocketLauncher(edict_t *ent)
{
    static const int pause_frames[] = {25, 33, 42, 50, 0};
    static const int fire_frames[]  = {5, 0};

    Weapon_Generic(ent, 4, 12, 50, 54, pause_frames, fire_frames, Weapon_RocketLauncher_Fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 4, 12, 50, 54, pause_frames, fire_frames, Weapon_RocketLauncher_Fire);

}

/*
======================================================================

BLASTER / HYPERBLASTER

======================================================================
*/

static void Blaster_Fire(edict_t *ent, const vec3_t g_offset, int damage, bool hyper, int effect)
{
    vec3_t  forward, right;
    vec3_t  start;
    vec3_t  offset;

    if (is_quad)
//      damage *= 4;
        damage *= damage_multiplier;        //pgm

    AngleVectors(ent->client->v_angle, forward, right, NULL);
    VectorSet(offset, 24, 8, ent->viewheight - 8);
    VectorAdd(offset, g_offset, offset);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -1;

    if (hyper || !ARS_FireBolt(ent, start, forward, damage))    // ARS: the blaster's own bolt (arsenal)
        fire_blaster(ent, start, forward, damage, 1000, effect, hyper);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    if (hyper)
        gi.WriteByte(MZ_HYPERBLASTER | is_silenced);
    else
        gi.WriteByte(MZ_BLASTER | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    PlayerNoise(ent, start, PNOISE_WEAPON);
}

static void Weapon_Blaster_Fire(edict_t *ent)
{
    int     damage;

    if (deathmatch->value)
        damage = 15;
    else
        damage = 10;
    Blaster_Fire(ent, vec3_origin, damage, false, EF_BLASTER);
    ARS_BlasterShot(ent);   // ARS: counts the pair (arsenal)
    ent->client->ps.gunframe++;
}

void Weapon_Blaster(edict_t *ent)
{
    static const int pause_frames[] = {19, 32, 0};
    static const int fire_frames[]  = {5, 0};

    ARS_BlasterThink(ent);  // ARS: two bolts at the player's own pace, then a pause (arsenal)

    Weapon_Generic(ent, 4, 8, 52, 55, pause_frames, fire_frames, Weapon_Blaster_Fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 4, 8, 52, 55, pause_frames, fire_frames, Weapon_Blaster_Fire);

}

static void Weapon_HyperBlaster_Fire(edict_t *ent)
{
    float   rotation;
    vec3_t  offset;
    int     effect;
    int     damage;

    ent->client->weapon_sound = gi.soundindex("weapons/hyprbl1a.wav");

    if (!(ent->client->buttons & BUTTON_ATTACK)) {
        ent->client->ps.gunframe++;
    } else {
        if (! ent->client->pers.inventory[ent->client->ammo_index]) {
            if (level.framenum >= ent->pain_debounce_framenum) {
                gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
                ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
            }
            NoAmmoWeaponChange(ent);
        } else {
            rotation = (ent->client->ps.gunframe - 5) * (M_PIf / 3);
            offset[0] = -4 * sinf(rotation);
            offset[1] = 0;
            offset[2] = 4 * cosf(rotation);

            if ((ent->client->ps.gunframe == 6) || (ent->client->ps.gunframe == 9))
                effect = EF_HYPERBLASTER;
            else
                effect = 0;
            if (deathmatch->value)
                damage = 15;
            else
                damage = 20;
            Blaster_Fire(ent, offset, damage, true, effect);
            if (!((int)dmflags->value & DF_INFINITE_AMMO))
                ent->client->pers.inventory[ent->client->ammo_index]--;

            ent->client->anim_priority = ANIM_ATTACK;
            if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
                ent->s.frame = FRAME_crattak1 - 1;
                ent->client->anim_end = FRAME_crattak9;
            } else {
                ent->s.frame = FRAME_attack1 - 1;
                ent->client->anim_end = FRAME_attack8;
            }
        }

        ent->client->ps.gunframe++;
        if (ent->client->ps.gunframe == 12 && ent->client->pers.inventory[ent->client->ammo_index])
            ent->client->ps.gunframe = 6;
    }

    if (ent->client->ps.gunframe == 12) {
        gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/hyprbd1a.wav"), 1, ATTN_NORM, 0);
        ent->client->weapon_sound = 0;
    }
}

void Weapon_HyperBlaster(edict_t *ent)
{
    static const int pause_frames[] = {0};
    static const int fire_frames[]  = {6, 7, 8, 9, 10, 11, 0};

    Weapon_Generic(ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);

}

// ARS: the arsenal mod's Nailgun, an item of its own (g_items.c, the end of the list).  It wears the
// HyperBlaster's view model, so it runs that model's frames; the fire button is taken first, and the
// gun's work is done once a server frame in src/arsenal/ars_nail.c.
void Weapon_ArsNailgun(edict_t *ent)
{
    static const int pause_frames[] = {0};
    static const int fire_frames[]  = {6, 7, 8, 9, 10, 11, 0};

    ARS_NailThink(ent);
    Weapon_Generic(ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);
}

static void Machinegun_Fire(edict_t *ent);     // ARS: defined further down

// ARS: the arsenal mod's vampire gun, an item of its own wearing the Machinegun's view model
// (src/arsenal/ars_vamp.c).
void Weapon_ArsVampire(edict_t *ent)
{
    static const int pause_frames[] = {23, 45, 0};
    static const int fire_frames[]  = {4, 5, 0};

    ARS_VampThink(ent);
    Weapon_Generic(ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);
}

/*
======================================================================

MACHINEGUN / CHAINGUN

======================================================================
*/

static void Machinegun_Fire(edict_t *ent)
{
    int i;
    vec3_t      start;
    vec3_t      forward, right;
    vec3_t      angles;
    int         damage = 8;
    int         kick = 2;
    vec3_t      offset;

    if (!(ent->client->buttons & BUTTON_ATTACK)) {
        ent->client->machinegun_shots = 0;
        ent->client->ps.gunframe++;
        return;
    }

    if (ent->client->ps.gunframe == 5)
        ent->client->ps.gunframe = 4;
    else
        ent->client->ps.gunframe = 5;

    if (ent->client->pers.inventory[ent->client->ammo_index] < 1) {
        ent->client->ps.gunframe = 6;
        if (level.framenum >= ent->pain_debounce_framenum) {
            gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
            ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
        }
        NoAmmoWeaponChange(ent);
        return;
    }

    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      kick *= 4;
        kick *= damage_multiplier;
//PGM
    }

    for (i = 1; i < 3; i++) {
        ent->client->kick_origin[i] = crandom() * 0.35f;
        ent->client->kick_angles[i] = crandom() * 0.7f;
    }
    ent->client->kick_origin[0] = crandom() * 0.35f;
    ent->client->kick_angles[0] = ent->client->machinegun_shots * -1.5f;

    // raise the gun as it is firing
    if (!deathmatch->value) {
        ent->client->machinegun_shots++;
        if (ent->client->machinegun_shots > 9)
            ent->client->machinegun_shots = 9;
    }

    // get start / end positions
    VectorAdd(ent->client->v_angle, ent->client->kick_angles, angles);
    AngleVectors(angles, forward, right, NULL);
    VectorSet(offset, 0, 8, ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);
    fire_bullet(ent, start, forward, damage, kick, DEFAULT_BULLET_HSPREAD, DEFAULT_BULLET_VSPREAD, MOD_MACHINEGUN);

    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_MACHINEGUN | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;

    ent->client->anim_priority = ANIM_ATTACK;
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->s.frame = FRAME_crattak1 - (int)(random() + 0.25f);
        ent->client->anim_end = FRAME_crattak9;
    } else {
        ent->s.frame = FRAME_attack1 - (int)(random() + 0.25f);
        ent->client->anim_end = FRAME_attack8;
    }
}

void Weapon_Machinegun(edict_t *ent)
{
    static const int pause_frames[] = {23, 45, 0};
    static const int fire_frames[]  = {4, 5, 0};

    ARS_SpinThink(ent);     // ARS: as the Spin-up's stand-in the Machinegun never fires (arsenal)
    Weapon_Generic(ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);

}

static void Chaingun_Fire(edict_t *ent)
{
    int         i;
    int         shots;
    vec3_t      start;
    vec3_t      forward, right, up;
    float       r, u;
    vec3_t      offset;
    int         damage;
    int         kick = 2;

    if (deathmatch->value)
        damage = 6;
    else
        damage = 8;

    if (ent->client->ps.gunframe == 5)
        gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/chngnu1a.wav"), 1, ATTN_IDLE, 0);

    if ((ent->client->ps.gunframe == 14) && !(ent->client->buttons & BUTTON_ATTACK)) {
        ent->client->ps.gunframe = 32;
        ent->client->weapon_sound = 0;
        return;
    } else if ((ent->client->ps.gunframe == 21) && (ent->client->buttons & BUTTON_ATTACK)
               && ent->client->pers.inventory[ent->client->ammo_index]) {
        ent->client->ps.gunframe = 15;
    } else {
        ent->client->ps.gunframe++;
    }

    if (ent->client->ps.gunframe == 22) {
        ent->client->weapon_sound = 0;
        gi.sound(ent, CHAN_AUTO, gi.soundindex("weapons/chngnd1a.wav"), 1, ATTN_IDLE, 0);
    } else {
        ent->client->weapon_sound = gi.soundindex("weapons/chngnl1a.wav");
    }

    ent->client->anim_priority = ANIM_ATTACK;
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->s.frame = FRAME_crattak1 - (ent->client->ps.gunframe & 1);
        ent->client->anim_end = FRAME_crattak9;
    } else {
        ent->s.frame = FRAME_attack1 - (ent->client->ps.gunframe & 1);
        ent->client->anim_end = FRAME_attack8;
    }

    if (ent->client->ps.gunframe <= 9)
        shots = 1;
    else if (ent->client->ps.gunframe <= 14) {
        if (ent->client->buttons & BUTTON_ATTACK)
            shots = 2;
        else
            shots = 1;
    } else
        shots = 3;

    if (ent->client->pers.inventory[ent->client->ammo_index] < shots)
        shots = ent->client->pers.inventory[ent->client->ammo_index];

    if (!shots) {
        if (level.framenum >= ent->pain_debounce_framenum) {
            gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
            ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
        }
        NoAmmoWeaponChange(ent);
        return;
    }

    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      kick *= 4;
        kick *= damage_multiplier;
//PGM
    }

    for (i = 0; i < 3; i++) {
        ent->client->kick_origin[i] = crandom() * 0.35f;
        ent->client->kick_angles[i] = crandom() * 0.7f;
    }

    for (i = 0; i < shots; i++) {
        // get start / end positions
        AngleVectors(ent->client->v_angle, forward, right, up);
        r = 7 + crandom() * 4;
        u = crandom() * 4;
        VectorSet(offset, 0, r, u + ent->viewheight - 8);
        P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

        fire_bullet(ent, start, forward, damage, kick, DEFAULT_BULLET_HSPREAD, DEFAULT_BULLET_VSPREAD, MOD_CHAINGUN);
    }

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte((MZ_CHAINGUN1 + shots - 1) | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= shots;
}

void Weapon_Chaingun(edict_t *ent)
{
    static const int pause_frames[] = {38, 43, 51, 61, 0};
    static const int fire_frames[]  = {5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 0};

    ARS_OverThink(ent);     // ARS: as Overburn's stand-in the Chaingun never fires (arsenal)
    Weapon_Generic(ent, 4, 31, 61, 64, pause_frames, fire_frames, Chaingun_Fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 4, 31, 61, 64, pause_frames, fire_frames, Chaingun_Fire);

}

/*
======================================================================

SHOTGUN / SUPERSHOTGUN

======================================================================
*/

static void weapon_shotgun_fire(edict_t *ent)
{
    vec3_t      start;
    vec3_t      forward, right;
    vec3_t      offset;
    int         damage = 4;
    int         kick = 8;

    if (ent->client->ps.gunframe == 9) {
        ent->client->ps.gunframe++;
        return;
    }

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -2;

    VectorSet(offset, 0, 8,  ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      kick *= 4;
        kick *= damage_multiplier;
//PGM
    }

    if (ARS_HydraFire(ent, start, forward, damage, kick)) {    // ARS: the Hydra's barrels and choke (arsenal)
    } else if (deathmatch->value)
        fire_shotgun(ent, start, forward, damage, kick, 500, 500, DEFAULT_DEATHMATCH_SHOTGUN_COUNT, MOD_SHOTGUN);
    else
        fire_shotgun(ent, start, forward, damage, kick, 500, 500, DEFAULT_SHOTGUN_COUNT, MOD_SHOTGUN);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_SHOTGUN | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;
    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_Shotgun(edict_t *ent)
{
    static const int pause_frames[] = {22, 28, 34, 0};
    static const int fire_frames[]  = {8, 9, 0};

    Weapon_Generic(ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_shotgun_fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_shotgun_fire);
}

static void weapon_supershotgun_fire(edict_t *ent)
{
    vec3_t      start;
    vec3_t      forward, right;
    vec3_t      offset;
    vec3_t      v;
    int         damage = 6;
    int         kick = 12;

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -2;

    VectorSet(offset, 0, 8,  ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      kick *= 4;
        kick *= damage_multiplier;
//PGM
    }

    v[PITCH] = ent->client->v_angle[PITCH];
    v[YAW]   = ent->client->v_angle[YAW] - 5;
    v[ROLL]  = ent->client->v_angle[ROLL];
    AngleVectors(v, forward, NULL, NULL);
    fire_shotgun(ent, start, forward, damage, kick, DEFAULT_SHOTGUN_HSPREAD, DEFAULT_SHOTGUN_VSPREAD, DEFAULT_SSHOTGUN_COUNT / 2, MOD_SSHOTGUN);
    v[YAW]   = ent->client->v_angle[YAW] + 5;
    AngleVectors(v, forward, NULL, NULL);
    fire_shotgun(ent, start, forward, damage, kick, DEFAULT_SHOTGUN_HSPREAD, DEFAULT_SHOTGUN_VSPREAD, DEFAULT_SSHOTGUN_COUNT / 2, MOD_SSHOTGUN);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_SSHOTGUN | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;
    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= 2;
}

void Weapon_SuperShotgun(edict_t *ent)
{
    static const int pause_frames[] = {29, 42, 57, 0};
    static const int fire_frames[]  = {7, 0};

    ARS_FlamerThink(ent);   // ARS: as the flamethrower's stand-in the Super Shotgun never fires (arsenal)
    Weapon_Generic(ent, 6, 17, 57, 61, pause_frames, fire_frames, weapon_supershotgun_fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 6, 17, 57, 61, pause_frames, fire_frames, weapon_supershotgun_fire);
}

/*
======================================================================

RAILGUN

======================================================================
*/

static void weapon_railgun_fire(edict_t *ent)
{
    vec3_t      start;
    vec3_t      forward, right;
    vec3_t      offset;
    int         damage;
    int         kick;

    if (G_IsOspRuleset()) {
        damage = (int)damage_railgun->value;
        kick = 200;
    } else if (deathmatch->value) {
        // normal damage is too extreme in dm
        damage = 100;
        kick = 200;
    } else {
        damage = 150;
        kick = 250;
    }

    if (is_quad) {
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//      kick *= 4;
        kick *= damage_multiplier;
//PGM
    }

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -3, ent->client->kick_origin);
    ent->client->kick_angles[0] = -3;

    VectorSet(offset, 0, 7,  ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);
    fire_rail(ent, start, forward, damage, kick);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_RAILGUN | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;
    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_Railgun(edict_t *ent)
{
    static const int pause_frames[] = {56, 0};
    static const int fire_frames[]  = {4, 0};

    Weapon_Generic(ent, 3, 18, 56, 61, pause_frames, fire_frames, weapon_railgun_fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 3, 18, 56, 61, pause_frames, fire_frames, weapon_railgun_fire);
}

/*
======================================================================

BFG10K

======================================================================
*/

static void weapon_bfg_fire(edict_t *ent)
{
    vec3_t  offset, start;
    vec3_t  forward, right;
    int     damage;
    float   damage_radius = 1000;

    if (deathmatch->value)
        damage = 200;
    else
        damage = 500;

    if (ent->client->ps.gunframe == 9) {
        // send muzzle flash
        gi.WriteByte(svc_muzzleflash);
        gi.WriteShort(ent - g_edicts);
        gi.WriteByte(MZ_BFG | is_silenced);
        gi.multicast(ent->s.origin, MULTICAST_PVS);

        ent->client->ps.gunframe++;

        PlayerNoise(ent, ent->s.origin, PNOISE_WEAPON);
        return;
    }

    // cells can go down during windup (from power armor hits), so
    // check again and abort firing if we don't have enough now
    if (ent->client->pers.inventory[ent->client->ammo_index] < 50) {
        ent->client->ps.gunframe++;
        return;
    }

    if (is_quad)
//PGM
//      damage *= 4;
        damage *= damage_multiplier;
//PGM

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -2, ent->client->kick_origin);

    // make a big pitch kick with an inverse fall
    ent->client->v_dmg_pitch = -40;
    ent->client->v_dmg_roll = crandom() * 8;
    ent->client->v_dmg_time = level.time + DAMAGE_TIME;

    VectorSet(offset, 8, 8, ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);
    fire_bfg(ent, start, forward, damage, 400, damage_radius);

    ent->client->ps.gunframe++;

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= 50;
}

void Weapon_BFG(edict_t *ent)
{
    static const int pause_frames[] = {39, 45, 50, 55, 0};
    static const int fire_frames[]  = {9, 17, 0};

    Weapon_Generic(ent, 8, 32, 55, 58, pause_frames, fire_frames, weapon_bfg_fire);

    // RAFAEL
    if (is_quadfire)
        Weapon_Generic(ent, 8, 32, 55, 58, pause_frames, fire_frames, weapon_bfg_fire);
}

//======================================================================

// RAFAEL
/*
    RipperGun
*/

// The Ion Ripper's damage per ion before Quad or Double Damage.  These are the
// Reckoning's two numbers, and the `deathmatch` test is its own, kept in this
// file.  weapon_ionripper_fire fires with this value, and ionripper_touch
// compares a shot against it to tell a multiplied one apart (R-MP-28).
int G_IonRipperDamage(void)
{
    if (deathmatch->value) {
        // tone down for deathmatch
        return 30;
    }
    return 50;
}

void weapon_ionripper_fire(edict_t *ent)
{
    vec3_t  start;
    vec3_t  forward, right;
    vec3_t  offset;
    vec3_t  tempang;
    int     damage;

    damage = G_IonRipperDamage();

    // `damage_multiplier`, not the Reckoning's `* 4`: Ground Zero's
    // P_DamageModifier sets `is_quad` for Double Damage too and puts the real
    // factor here, so the pack's literal quadrupled a doubled shot and capped a
    // quad-plus-double one at four.  Every other weapon reads the factor.
    if (is_quad)
        damage *= damage_multiplier;

    // XATRIX, and a latent bug in the shipped game rather than a merge artifact.
    // The original computes a `kick` here -- 40 in deathmatch, 60 otherwise,
    // quadrupled under Quad -- and then never passes it to anything:
    // fire_ionripper() takes no kick parameter at all.  So the Ion Ripper has
    // applied no knockback in any released Reckoning build.
    //
    // The dead variable is removed rather than silenced, and the behaviour is
    // deliberately not "fixed": the donor keeps its own feature, and giving
    // the Ion Ripper knockback it has never had would make Colosseum play
    // differently from the game it reproduces.  The values are
    // recorded here so a later decision to change it has them.
    // Found by clang's -Wunused-but-set-variable under -Werror; gcc did not
    // report it, which is the case for keeping both compilers gating.

    VectorCopy(ent->client->v_angle, tempang);
    tempang[YAW] += crandom();

    AngleVectors(tempang, forward, right, NULL);

    VectorScale(forward, -3, ent->client->kick_origin);
    ent->client->kick_angles[0] = -3;

    // VectorSet (offset, 0, 7, ent->viewheight - 8);
    VectorSet(offset, 16, 7, ent->viewheight - 8);

    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    fire_ionripper(ent, start, forward, damage, 500, EF_IONRIPPER);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_IONRIPPER | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    ent->client->ps.gunframe++;
    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= ent->client->pers.weapon->quantity;

    if (ent->client->pers.inventory[ent->client->ammo_index] < 0)
        ent->client->pers.inventory[ent->client->ammo_index] = 0;
}

void Weapon_Ionripper(edict_t *ent)
{
    static int pause_frames[] = {36, 0};
    static int fire_frames[] = {5, 0};

    ARS_SaberThink(ent);    // ARS: as the saber's stand-in the Ion Ripper never fires (arsenal)
    Weapon_Generic(ent, 4, 6, 36, 39, pause_frames, fire_frames, weapon_ionripper_fire);

    if (is_quadfire)
        Weapon_Generic(ent, 4, 6, 36, 39, pause_frames, fire_frames, weapon_ionripper_fire);
}

//
//  Phalanx
//

void weapon_phalanx_fire(edict_t *ent)
{
    vec3_t      start;
    vec3_t      forward, right, up;
    vec3_t      offset;
    vec3_t      v;
    int         damage;
    float       damage_radius;
    int         radius_damage;

    damage = 70 + (int)(random() * 10.0);
    radius_damage = 120;
    damage_radius = 120;

    // The factor, as weapon_ionripper_fire says.
    if (is_quad) {
        damage *= damage_multiplier;
        radius_damage *= damage_multiplier;
    }

    AngleVectors(ent->client->v_angle, forward, right, NULL);

    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -2;

    VectorSet(offset, 0, 8,  ent->viewheight - 8);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    if (ent->client->ps.gunframe == 8) {
        v[PITCH] = ent->client->v_angle[PITCH];
        v[YAW]   = ent->client->v_angle[YAW] - 1.5;
        v[ROLL]  = ent->client->v_angle[ROLL];
        AngleVectors(v, forward, right, up);

        radius_damage = 30;
        damage_radius = 120;
        // The second ball's own splash, and it is multiplied like the first's:
        // the Reckoning assigns it after the quad block above, which made the
        // second ball the one shot of a Quad or Double Damage Phalanx with an
        // unmultiplied splash.
        if (is_quad)
            radius_damage *= damage_multiplier;

        fire_plasma(ent, start, forward, damage, 725, damage_radius, radius_damage);

        if (!((int)dmflags->value & DF_INFINITE_AMMO))
            ent->client->pers.inventory[ent->client->ammo_index]--;
    } else {
        v[PITCH] = ent->client->v_angle[PITCH];
        v[YAW]   = ent->client->v_angle[YAW] + 1.5;
        v[ROLL]  = ent->client->v_angle[ROLL];
        AngleVectors(v, forward, right, up);
        fire_plasma(ent, start, forward, damage, 725, damage_radius, radius_damage);

        // send muzzle flash
        gi.WriteByte(svc_muzzleflash);
        gi.WriteShort(ent - g_edicts);
        gi.WriteByte(MZ_PHALANX | is_silenced);
        gi.multicast(ent->s.origin, MULTICAST_PVS);

        PlayerNoise(ent, start, PNOISE_WEAPON);
    }

    ent->client->ps.gunframe++;

}

void Weapon_Phalanx(edict_t *ent)
{
    static int  pause_frames[]  = {29, 42, 55, 0};
    static int  fire_frames[]   = {7, 8, 0};

    ARS_FlareThink(ent);    // ARS: as the flare gun's stand-in the Phalanx never fires (arsenal)
    Weapon_Generic(ent, 5, 20, 58, 63, pause_frames, fire_frames, weapon_phalanx_fire);

    if (is_quadfire)
        Weapon_Generic(ent, 5, 20, 58, 63, pause_frames, fire_frames, weapon_phalanx_fire);

}

/*
======================================================================

TRAP

======================================================================
*/

#define TRAP_TIMER          5.0
#define TRAP_MINSPEED       300
#define TRAP_MAXSPEED       700

static void weapon_trap_fire(edict_t *ent, bool held)
{
    vec3_t  offset;
    vec3_t  forward, right;
    vec3_t  start;
    int     damage;
    float   timer;
    int     speed;
    float   radius;

    timer = (ent->client->grenade_framenum - level.framenum) * FRAMETIME;

    // Which blast this trap carries.  A trap whose cook time has run out goes
    // off in the hand, in fire_trap, for sv_trap_held_* (R-MP-26).  A trap
    // that is thrown carries sv_trap_expl_*, for the blast it makes if it is
    // shot to pieces (R-MP-27).  The Reckoning had a single pair, 125 and
    // 125 + 40, which only the first case ever used.  The radius is not
    // multiplied, as before.
    if (timer <= 0) {
        damage = sv_trap_held_damage->value;
        radius = sv_trap_held_radius->value;
    } else {
        damage = sv_trap_expl_damage->value;
        radius = sv_trap_expl_radius->value;
    }
    // The factor, as weapon_ionripper_fire says.
    if (is_quad)
        damage *= damage_multiplier;

    VectorSet(offset, 8, 8, ent->viewheight - 8);
    AngleVectors(ent->client->v_angle, forward, right, NULL);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    speed = GRENADE_MINSPEED + (GRENADE_TIMER - timer) * ((GRENADE_MAXSPEED - GRENADE_MINSPEED) / GRENADE_TIMER);
    // fire_grenade2 (ent, start, forward, damage, speed, timer, radius, held);
    fire_trap(ent, start, forward, damage, speed, timer, radius, held);

// you don't get infinite traps!  ZOID
//  if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )

    ent->client->pers.inventory[ent->client->ammo_index]--;

    ent->client->grenade_framenum = level.framenum + 1.0f * BASE_FRAMERATE;
}

void Weapon_Trap(edict_t *ent)
{
    if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY)) {
        ChangeWeapon(ent);
        return;
    }

    if (ent->client->weaponstate == WEAPON_ACTIVATING) {
        ent->client->weaponstate = WEAPON_READY;
        ent->client->ps.gunframe = 16;
        return;
    }

    if (ent->client->weaponstate == WEAPON_READY) {
        if (((ent->client->latched_buttons | ent->client->buttons) & BUTTON_ATTACK)) {
            ent->client->latched_buttons &= ~BUTTON_ATTACK;
            if (ent->client->pers.inventory[ent->client->ammo_index]) {
                ent->client->ps.gunframe = 1;
                ent->client->weaponstate = WEAPON_FIRING;
                ent->client->grenade_framenum = 0;
            } else {
                if (level.framenum >= ent->pain_debounce_framenum) {
                    gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
                    ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
                }
                NoAmmoWeaponChange(ent);
            }
            return;
        }

        if ((ent->client->ps.gunframe == 29) || (ent->client->ps.gunframe == 34) || (ent->client->ps.gunframe == 39) || (ent->client->ps.gunframe == 48)) {
            if (Q_rand() & 15)
                return;
        }

        if (++ent->client->ps.gunframe > 48)
            ent->client->ps.gunframe = 16;
        return;
    }

    if (ent->client->weaponstate == WEAPON_FIRING) {
        if (ent->client->ps.gunframe == 5)
            // RAFAEL 16-APR-98
            // gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);
            gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/trapcock.wav"), 1, ATTN_NORM, 0);
        // END 16-APR-98

        if (ent->client->ps.gunframe == 11) {
            if (!ent->client->grenade_framenum) {
                ent->client->grenade_framenum = level.framenum + (GRENADE_TIMER + 0.2f) * BASE_FRAMERATE;
                // RAFAEL 16-APR-98
                ent->client->weapon_sound = gi.soundindex("weapons/traploop.wav");
                // END 16-APR-98
            }

            // they waited too long, detonate it in their hand
            if (!ent->client->grenade_blew_up && level.framenum >= ent->client->grenade_framenum) {
                ent->client->weapon_sound = 0;
                weapon_trap_fire(ent, true);
                ent->client->grenade_blew_up = true;
            }

            if (ent->client->buttons & BUTTON_ATTACK)
                return;

            if (ent->client->grenade_blew_up) {
                if (level.framenum >= ent->client->grenade_framenum) {
                    ent->client->ps.gunframe = 15;
                    ent->client->grenade_blew_up = false;
                } else {
                    return;
                }
            }
        }

        if (ent->client->ps.gunframe == 12) {
            ent->client->weapon_sound = 0;
            weapon_trap_fire(ent, false);
            if (ent->client->pers.inventory[ent->client->ammo_index] == 0)
                NoAmmoWeaponChange(ent);
        }

        if ((ent->client->ps.gunframe == 15) && (level.framenum < ent->client->grenade_framenum))
            return;

        ent->client->ps.gunframe++;

        if (ent->client->ps.gunframe == 16) {
            ent->client->grenade_framenum = 0;
            ent->client->weaponstate = WEAPON_READY;
        }
    }
}
// ROGUE MODS BELOW
//======================================================================

//
// CHAINFIST
//
#define CHAINFIST_REACH 64

void weapon_chainfist_fire(edict_t *ent)
{
    vec3_t  offset;
    vec3_t  forward, right, up;
    vec3_t  start;
    int     damage;

    if (ARS_SawOwns(ent)) {     // ARS: the chainsaw does its own work each server frame (arsenal)
        ent->client->ps.gunframe++;
        return;
    }

    damage = 15;
    if (deathmatch->value)
        damage = 30;

    if (is_quad)
        damage *= damage_multiplier;

    AngleVectors(ent->client->v_angle, forward, right, up);

    // kick back
    VectorScale(forward, -2, ent->client->kick_origin);
    ent->client->kick_angles[0] = -1;

    // set start point
    VectorSet(offset, 0, 8, ent->viewheight - 4);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    fire_player_melee(ent, start, forward, CHAINFIST_REACH, damage, 100, 1, MOD_CHAINFIST);

    PlayerNoise(ent, start, PNOISE_WEAPON);

    ent->client->ps.gunframe++;
    ent->client->pers.inventory[ent->client->ammo_index] -= ent->client->pers.weapon->quantity;
}

// this spits out some smoke from the motor. it's a two-stroke, you know.
void chainfist_smoke(edict_t *ent)
{
    vec3_t  tempVec, forward, right, up;
    vec3_t  offset;

    AngleVectors(ent->client->v_angle, forward, right, up);
    VectorSet(offset, 8, 8, ent->viewheight - 4);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, tempVec);

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_CHAINFIST_SMOKE);
    gi.WritePosition(tempVec);
    gi.unicast(ent, 0);
//  gi.multicast (tempVec, MULTICAST_PVS);
}

#define HOLD_FRAMES         0

static void Weapon_ChainFist_Frame(edict_t *ent)
{
    static int  pause_frames[]  = {0};
    static int  fire_frames[]   = {8, 9, 16, 17, 18, 30, 31, 0};

    // these are caches for the sound index. there's probably a better way to do this.
//  static int  idle_index;
//  static int  attack_index;
    float       chance = 0;
    int         last_sequence;

    last_sequence = 0;

    // load chainsaw sounds and store the indexes for later use.
//  if(!idle_index && !attack_index)
//  {
//      idle_index = gi.soundindex("weapons/sawidle.wav");
//      attack_index = gi.soundindex("weapons/sawhit.wav");
//  }

    if (ent->client->ps.gunframe == 13 ||
        ent->client->ps.gunframe == 23)         // end of attack, go idle
        ent->client->ps.gunframe = 32;

#if HOLD_FRAMES
    else if (ent->client->ps.gunframe == 9 && ((ent->client->buttons) & BUTTON_ATTACK))
        ent->client->ps.gunframe = 7;
    else if (ent->client->ps.gunframe == 18 && ((ent->client->buttons) & BUTTON_ATTACK))
        ent->client->ps.gunframe = 16;
#endif

    // holds for idle sequence
    else if (ent->client->ps.gunframe == 42 && (Q_rand() & 7)) {
        if ((ent->client->pers.hand != CENTER_HANDED) && random() < 0.4f)
            chainfist_smoke(ent);
//      ent->client->ps.gunframe = 40;
    } else if (ent->client->ps.gunframe == 51 && (Q_rand() & 7)) {
        if ((ent->client->pers.hand != CENTER_HANDED) && random() < 0.4f)
            chainfist_smoke(ent);
//      ent->client->ps.gunframe = 49;
    }

    // set the appropriate weapon sound.
    if (ent->client->weaponstate == WEAPON_FIRING)
//      ent->client->weapon_sound = attack_index;
        ent->client->weapon_sound = gi.soundindex("weapons/sawhit.wav");
    else if (ent->client->weaponstate == WEAPON_DROPPING)
        ent->client->weapon_sound = 0;
    else
//      ent->client->weapon_sound = idle_index;
        ent->client->weapon_sound = gi.soundindex("weapons/sawidle.wav");

    ARS_SawStalled(ent);    // ARS: a stalled saw is silent and does not swing (arsenal)

    Weapon_Generic(ent, 4, 32, 57, 60, pause_frames, fire_frames, weapon_chainfist_fire);

//  gi.dprintf("chainfist %d\n", ent->client->ps.gunframe);
    if ((ent->client->buttons) & BUTTON_ATTACK) {
        if (ent->client->ps.gunframe == 13 ||
            ent->client->ps.gunframe == 23 ||
            ent->client->ps.gunframe == 32) {
            last_sequence = ent->client->ps.gunframe;
            ent->client->ps.gunframe = 6;
        }
    }

    if (ent->client->ps.gunframe == 6) {
        chance = random();
        if (last_sequence == 13)        // if we just did sequence 1, do 2 or 3.
            chance -= 0.34f;
        else if (last_sequence == 23)   // if we just did sequence 2, do 1 or 3
            chance += 0.33f;
        else if (last_sequence == 32) { // if we just did sequence 3, do 1 or 2
            if (chance >= 0.33f)
                chance += 0.34f;
        }

        if (chance < 0.33f)
            ent->client->ps.gunframe = 14;
        else if (chance < 0.66f)
            ent->client->ps.gunframe = 24;
    }

}

void Weapon_ChainFist(edict_t *ent)
{
    const gitem_t *held = ent->client->pers.weapon;

    Weapon_ChainFist_Frame(ent);

    // Quad Fire, as Weapon_ProxLauncher says -- the whole frame a second
    // time and not only Weapon_Generic, because the jumps around that call
    // are what end each of the three attacks and chain the next one; a bare
    // second call would step across them and saw on after the button was let
    // go.  Not after a first pass that finished a weapon change: this frame
    // sets the saw's sound, which would then play over the new weapon.  The
    // ETF rifle and the plasma beam are built the same way.
    if (is_quadfire && ent->client->pers.weapon == held)
        Weapon_ChainFist_Frame(ent);
}

//
// Disintegrator
//

void weapon_tracker_fire(edict_t *self)
{
    vec3_t      forward, right;
    vec3_t      start;
    vec3_t      end;
    vec3_t      offset;
    edict_t     *enemy;
    trace_t     tr;
    int         damage;
    vec3_t      mins, maxs;

    // PMM - felt a little high at 25
    if (deathmatch->value)
        damage = 30;
    else
        damage = 45;

    if (is_quad)
        damage *= damage_multiplier;        //pgm

    VectorSet(mins, -16, -16, -16);
    VectorSet(maxs, 16, 16, 16);
    AngleVectors(self->client->v_angle, forward, right, NULL);
    VectorSet(offset, 24, 8, self->viewheight - 8);
    P_ProjectSource(self->client, self->s.origin, offset, forward, right, start);

    // FIXME - can we shorten this? do we need to?
    VectorMA(start, 8192, forward, end);
    enemy = NULL;
    //PMM - doing two traces .. one point and one box.
    tr = gi.trace(start, vec3_origin, vec3_origin, end, self, MASK_SHOT);
    if (tr.ent != world) {
        if (tr.ent->svflags & SVF_MONSTER || tr.ent->client || tr.ent->svflags & SVF_DAMAGEABLE) {
            if (tr.ent->health > 0)
                enemy = tr.ent;
        }
    } else {
        tr = gi.trace(start, mins, maxs, end, self, MASK_SHOT);
        if (tr.ent != world) {
            if (tr.ent->svflags & SVF_MONSTER || tr.ent->client || tr.ent->svflags & SVF_DAMAGEABLE) {
                if (tr.ent->health > 0)
                    enemy = tr.ent;
            }
        }
    }

    VectorScale(forward, -2, self->client->kick_origin);
    self->client->kick_angles[0] = -1;

    fire_tracker(self, start, forward, damage, 1000, enemy);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(self - g_edicts);
    gi.WriteByte(MZ_TRACKER);
    gi.multicast(self->s.origin, MULTICAST_PVS);

    PlayerNoise(self, start, PNOISE_WEAPON);

    self->client->ps.gunframe++;
    // DF_INFINITE_AMMO, which Ground Zero's disruptor and ETF rifle were the
    // two weapons to ignore -- every other one tests it where it spends, and
    // under the same dmflag SpawnItem takes the flechette boxes off the map,
    // so the rifle simply ran dry.
    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        self->client->pers.inventory[self->client->ammo_index] -= self->client->pers.weapon->quantity;
}

void Weapon_Disintegrator(edict_t *ent)
{
    static int  pause_frames[]  = {14, 19, 23, 0};
//  static int  fire_frames[]   = {7, 0};
    static int  fire_frames[]   = {5, 0};

    ARS_ShockThink(ent);    // ARS: as the shock scatter's stand-in the Disruptor never fires (arsenal)
    Weapon_Generic(ent, 4, 9, 29, 34, pause_frames, fire_frames, weapon_tracker_fire);

    // Quad Fire, as Weapon_ProxLauncher says.
    if (is_quadfire)
        Weapon_Generic(ent, 4, 9, 29, 34, pause_frames, fire_frames, weapon_tracker_fire);
}

/*
======================================================================

ETF RIFLE

======================================================================
*/
void weapon_etf_rifle_fire(edict_t *ent)
{
    vec3_t  forward, right, up;
    vec3_t  start, tempPt;
    int     damage;
    int     kick = 3;
    int     i;
    vec3_t  offset;

    if (deathmatch->value)
        damage = 10;
    else
        damage = 10;

    // PGM - adjusted to use the quantity entry in the weapon structure.
    if (ent->client->pers.inventory[ent->client->ammo_index] < ent->client->pers.weapon->quantity) {
        VectorClear(ent->client->kick_origin);
        VectorClear(ent->client->kick_angles);
        ent->client->ps.gunframe = 8;

        if (level.framenum >= ent->pain_debounce_framenum) {
            gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
            ent->pain_debounce_framenum = level.framenum + 1 * BASE_FRAMERATE;
        }
        NoAmmoWeaponChange(ent);
        return;
    }

    if (is_quad) {
        damage *= damage_multiplier;
        kick *= damage_multiplier;
    }

    for (i = 0; i < 3; i++) {
        ent->client->kick_origin[i] = crandom() * 0.85f;
        ent->client->kick_angles[i] = crandom() * 0.85f;
    }

    // get start / end positions
//  AngleVectors (angles, forward, right, NULL);
//  gi.dprintf("v_angle: %s\n", vtos(ent->client->v_angle));
    AngleVectors(ent->client->v_angle, forward, right, up);

    // FIXME - set correct frames for different offsets.

    if (ent->client->ps.gunframe == 6) {                // right barrel
//      gi.dprintf("right\n");
        VectorSet(offset, 15, 8, -8);
    } else {                                    // left barrel
//      gi.dprintf("left\n");
        VectorSet(offset, 15, 6, -8);
    }

    VectorCopy(ent->s.origin, tempPt);
    tempPt[2] += ent->viewheight;
    P_ProjectSource2(ent->client, tempPt, offset, forward, right, up, start);
//  gi.dprintf("start: %s\n", vtos(start));
    fire_flechette(ent, start, forward, damage, 750, kick);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_ETF_RIFLE);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    PlayerNoise(ent, start, PNOISE_WEAPON);

    ent->client->ps.gunframe++;
    // DF_INFINITE_AMMO, as weapon_tracker_fire says.
    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= ent->client->pers.weapon->quantity;

    ent->client->anim_priority = ANIM_ATTACK;
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->s.frame = FRAME_crattak1 - 1;
        ent->client->anim_end = FRAME_crattak9;
    } else {
        ent->s.frame = FRAME_attack1 - 1;
        ent->client->anim_end = FRAME_attack8;
    }

}

static void Weapon_ETF_Rifle_Frame(edict_t *ent)
{
    static int  pause_frames[]  = {18, 28, 0};
    static int  fire_frames[]   = {6, 7, 0};
//  static int  idle_seq;

    // note - if you change the fire frame number, fix the offset in weapon_etf_rifle_fire.

//  if (!(ent->client->buttons & BUTTON_ATTACK))
//      ent->client->machinegun_shots = 0;

    if (ent->client->weaponstate == WEAPON_FIRING) {
        if (ent->client->pers.inventory[ent->client->ammo_index] <= 0)
            ent->client->ps.gunframe = 8;
    }

    Weapon_Generic(ent, 4, 7, 37, 41, pause_frames, fire_frames, weapon_etf_rifle_fire);

    if (ent->client->ps.gunframe == 8 && (ent->client->buttons & BUTTON_ATTACK))
        ent->client->ps.gunframe = 6;

//  gi.dprintf("etf rifle %d\n", ent->client->ps.gunframe);
}

void Weapon_ETF_Rifle(edict_t *ent)
{
    const gitem_t *held = ent->client->pers.weapon;

    ARS_SweeperThink(ent);  // ARS: as the Skeet Sweeper's stand-in the ETF Rifle never fires (arsenal)
    Weapon_ETF_Rifle_Frame(ent);

    // Quad Fire, the whole frame as Weapon_ChainFist says: the loop back to
    // frame 6 is what keeps the rifle firing, and a bare second call, made
    // before it, would find the rifle at frame 8 and put it back to READY --
    // no faster than without the powerup.
    if (is_quadfire && ent->client->pers.weapon == held)
        Weapon_ETF_Rifle_Frame(ent);
}

// pgm - this now uses ent->client->pers.weapon->quantity like all the other weapons
//#define HEATBEAM_AMMO_USE     2
#define HEATBEAM_DM_DMG         15
#define HEATBEAM_SP_DMG         15

void Heatbeam_Fire(edict_t *ent)
{
    vec3_t      start;
    vec3_t      forward, right, up;
    vec3_t      offset;
    int         damage;
    int         kick;

    // for comparison, the hyperblaster is 15/20
    // jim requested more damage, so try 15/15 --- PGM 07/23/98
    if (deathmatch->value)
        damage = HEATBEAM_DM_DMG;
    else
        damage = HEATBEAM_SP_DMG;

    if (deathmatch->value)  // really knock 'em around in deathmatch
        kick = 75;
    else
        kick = 30;

//  if(ent->client->pers.inventory[ent->client->ammo_index] < HEATBEAM_AMMO_USE)
//  {
//      NoAmmoWeaponChange (ent);
//      return;
//  }

    ent->client->ps.gunframe++;
    ent->client->ps.gunindex = gi.modelindex("models/weapons/v_beamer2/tris.md2");

    if (is_quad) {
        damage *= damage_multiplier;
        kick *= damage_multiplier;
    }

    VectorClear(ent->client->kick_origin);
    VectorClear(ent->client->kick_angles);

    // get start / end positions
    AngleVectors(ent->client->v_angle, forward, right, up);

// This offset is the "view" offset for the beam start (used by trace)

    VectorSet(offset, 7, 2, ent->viewheight - 3);
    P_ProjectSource(ent->client, ent->s.origin, offset, forward, right, start);

    // This offset is the entity offset
    VectorSet(offset, 2, 7, -3);

    rogue_fire_heat(ent, start, forward, offset, damage, kick, false);

    // send muzzle flash
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_HEATBEAM | is_silenced);
    gi.multicast(ent->s.origin, MULTICAST_PVS);

    PlayerNoise(ent, start, PNOISE_WEAPON);

    if (!((int)dmflags->value & DF_INFINITE_AMMO))
        ent->client->pers.inventory[ent->client->ammo_index] -= ent->client->pers.weapon->quantity;

    ent->client->anim_priority = ANIM_ATTACK;
    if (ent->client->ps.pmove.pm_flags & PMF_DUCKED) {
        ent->s.frame = FRAME_crattak1 - 1;
        ent->client->anim_end = FRAME_crattak9;
    } else {
        ent->s.frame = FRAME_attack1 - 1;
        ent->client->anim_end = FRAME_attack8;
    }

}

static void Weapon_Heatbeam_Frame(edict_t *ent)
{
//  static int  pause_frames[]  = {38, 43, 51, 61, 0};
//  static int  fire_frames[]   = {5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 0};
    static int  pause_frames[]  = {35, 0};
//  static int  fire_frames[]   = {9, 0};
    static int  fire_frames[]   = {9, 10, 11, 12, 0};
//  static int  attack_index;
//  static int  off_model, on_model;

//  if ((g_showlogic) && (g_showlogic->value)) {
//      gi.dprintf ("Frame %d, skin %d\n", ent->client->ps.gunframe, ent->client->ps.gunskin);
//  }

//  if (!attack_index)
//  {
//      attack_index = gi.soundindex ("weapons/bfg__l1a.wav");
//      off_model = gi.modelindex ("models/weapons/v_beamer/tris.md2");
//      on_model = gi.modelindex ("models/weapons/v_beamer2/tris.md2");
    //ent->client->ps.gunindex = gi.modelindex(ent->client->pers.weapon->view_model);
//  }

    if (ent->client->weaponstate == WEAPON_FIRING) {
//      ent->client->weapon_sound = attack_index;
        ent->client->weapon_sound = gi.soundindex("weapons/bfg__l1a.wav");
        if ((ent->client->pers.inventory[ent->client->ammo_index] >= 2) && ((ent->client->buttons) & BUTTON_ATTACK)) {
//          if(ent->client->ps.gunframe >= 9 && ((ent->client->buttons) & BUTTON_ATTACK))
//          if(ent->client->ps.gunframe >= 12 && ((ent->client->buttons) & BUTTON_ATTACK))
            if (ent->client->ps.gunframe >= 13) {
                ent->client->ps.gunframe = 9;
//              ent->client->ps.gunframe = 8;
//              ent->client->ps.gunskin = 0;
//              ent->client->ps.gunindex = on_model;
                ent->client->ps.gunindex = gi.modelindex("models/weapons/v_beamer2/tris.md2");
            } else {
//              ent->client->ps.gunskin = 1;
//              ent->client->ps.gunindex = on_model;
                ent->client->ps.gunindex = gi.modelindex("models/weapons/v_beamer2/tris.md2");
            }
        } else {
//          ent->client->ps.gunframe = 10;
            ent->client->ps.gunframe = 13;
//          ent->client->ps.gunskin = 1;
//          ent->client->ps.gunindex = off_model;
            ent->client->ps.gunindex = gi.modelindex("models/weapons/v_beamer/tris.md2");
        }
    } else {
//      ent->client->ps.gunskin = 1;
//      ent->client->ps.gunindex = off_model;
        ent->client->ps.gunindex = gi.modelindex("models/weapons/v_beamer/tris.md2");
        ent->client->weapon_sound = 0;
    }

//  Weapon_Generic (ent, 8, 9, 39, 44, pause_frames, fire_frames, Heatbeam_Fire);
    Weapon_Generic(ent, 8, 12, 39, 44, pause_frames, fire_frames, Heatbeam_Fire);
}

void Weapon_Heatbeam(edict_t *ent)
{
    const gitem_t *held = ent->client->pers.weapon;

    Weapon_Heatbeam_Frame(ent);

    // Quad Fire, the whole frame as Weapon_ChainFist says, and for one more
    // reason here: Heatbeam_Fire spends without looking -- Ground Zero
    // commented its test out -- because the `>= 2` test above it ran once
    // per beam, and a bare second Weapon_Generic would fire on the first
    // pass's test and drive the cells below zero.  This frame also sets the
    // view model, which after a weapon change would put the beamer on the
    // new weapon.
    if (is_quadfire && ent->client->pers.weapon == held)
        Weapon_Heatbeam_Frame(ent);
}
