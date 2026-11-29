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
// g_combat.c

#include "g_local.h"
#include "ig/ig.h"
#include "bot/bl_main.h"
#include "tourney/osp_hooks.h"
#include "arena/arena.h"
#include "arena/ra2stats.h"

void M_SetEffects(edict_t *self);

/*
ROGUE
clean up heal targets for medic
*/
void cleanupHealTarget(edict_t *ent)
{
    ent->monsterinfo.healer = NULL;
    ent->takedamage = DAMAGE_YES;
    ent->monsterinfo.aiflags &= ~AI_RESURRECTING;
    M_SetEffects(ent);
}
/*
============
CanDamage

Returns true if the inflictor can directly damage the target.  Used for
explosions and melee attacks.
============
*/
bool CanDamage(edict_t *targ, edict_t *inflictor)
{
    vec3_t  dest;
    trace_t trace;

// bmodels need special checking because their origin is 0,0,0
    if (targ->movetype == MOVETYPE_PUSH) {
        VectorAvg(targ->absmin, targ->absmax, dest);
        trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, dest, inflictor, MASK_SOLID);
        if (trace.fraction == 1.0f)
            return true;
        if (trace.ent == targ)
            return true;
        return false;
    }

    trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, targ->s.origin, inflictor, MASK_SOLID);
    if (trace.fraction == 1.0f)
        return true;

    VectorCopy(targ->s.origin, dest);
    dest[0] += 15.0f;
    dest[1] += 15.0f;
    trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, dest, inflictor, MASK_SOLID);
    if (trace.fraction == 1.0f)
        return true;

    VectorCopy(targ->s.origin, dest);
    dest[0] += 15.0f;
    dest[1] -= 15.0f;
    trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, dest, inflictor, MASK_SOLID);
    if (trace.fraction == 1.0f)
        return true;

    VectorCopy(targ->s.origin, dest);
    dest[0] -= 15.0f;
    dest[1] += 15.0f;
    trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, dest, inflictor, MASK_SOLID);
    if (trace.fraction == 1.0f)
        return true;

    VectorCopy(targ->s.origin, dest);
    dest[0] -= 15.0f;
    dest[1] -= 15.0f;
    trace = gi.trace(inflictor->s.origin, vec3_origin, vec3_origin, dest, inflictor, MASK_SOLID);
    if (trace.fraction == 1.0f)
        return true;

    return false;
}

/*
============
Killed
============
*/
static void Killed(edict_t *targ, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
    if (targ->health < -999)
        targ->health = -999;

    if (targ->monsterinfo.aiflags & AI_MEDIC) {
        if (M_UsesRogueBehavior(targ)) {
            if (targ->enemy)
                cleanupHealTarget(targ->enemy);
        }
        // `owner` is id's claim and the Xatrix fixbot's under every flavour,
        // released under either arm.  id's medic_die frees it too -- "free him
        // up for another medic" -- but tests an `enemy` its Killed has already
        // pointed at the attacker, so the release is made here (R-CORE-11f).
        if (targ->enemy && targ->enemy->owner == targ)
            targ->enemy->owner = NULL;

        targ->monsterinfo.aiflags &= ~AI_MEDIC;
        targ->enemy = attacker;
    } else if (G_Ruleset() == RULESET_ARENA && targ == attacker) {
        // RA2 writes `if (targ != attacker) targ->enemy = attacker;`
        // here, and the difference is a whole feature: on a SELF-kill baseq2
        // overwrites `enemy` with the victim, and RA2's suicide announcer reads
        // that field to grade the fight the player just took themselves out of
        // ("ra/outstand.wav" and the two below it, RA_Obituary).  Overwritten,
        // it points at the corpse, whose `takedamage` is DAMAGE_YES rather than
        // the DAMAGE_AIM the announcer tests, so the sound could never play.
        //
        // Only under arena, and only for the self-kill: `enemy` is what
        // LookAtKiller aims the death camera with and what the deathmatch
        // scoreboard highlights, so every other ruleset keeps baseq2's answer.
    } else {
        targ->enemy = attacker;
    }

    if ((targ->svflags & SVF_MONSTER) && (targ->deadflag != DEAD_DEAD)) {
//      targ->svflags |= SVF_DEADMONSTER;   // now treat as a different content type
        //ROGUE - free up slot for spawned monster if it's spawned
        if (targ->monsterinfo.aiflags & AI_SPAWNED_CARRIER) {
            if (targ->monsterinfo.commander && targ->monsterinfo.commander->inuse &&
                !strcmp(targ->monsterinfo.commander->classname, "monster_carrier")) {
                targ->monsterinfo.commander->monsterinfo.monster_slots++;
//              if ((g_showlogic) && (g_showlogic->value))
//                  gi.dprintf ("g_combat: freeing up carrier slot - %d left\n", targ->monsterinfo.commander->monsterinfo.monster_slots);
            }
        }
        if (targ->monsterinfo.aiflags & AI_SPAWNED_MEDIC_C) {
            if (targ->monsterinfo.commander) {
                if (targ->monsterinfo.commander->inuse && !strcmp(targ->monsterinfo.commander->classname, "monster_medic_commander")) {
                    targ->monsterinfo.commander->monsterinfo.monster_slots++;
//                  if ((g_showlogic) && (g_showlogic->value))
//                      gi.dprintf ("g_combat: freeing up medic slot - %d left\n", targ->monsterinfo.commander->monsterinfo.monster_slots);
                }
//              else
//                  if ((g_showlogic) && (g_showlogic->value))
//                      gi.dprintf ("my commander is dead!  he's a %s\n", targ->monsterinfo.commander->classname);
            }
//          else if ((g_showlogic) && (g_showlogic->value))
//              gi.dprintf ("My commander is GONE\n");

        }
        if (targ->monsterinfo.aiflags & AI_SPAWNED_WIDOW) {
            // need to check this because we can have variable numbers of coop players
            if (targ->monsterinfo.commander && targ->monsterinfo.commander->inuse &&
                !strncmp(targ->monsterinfo.commander->classname, "monster_widow", 13)) {
                if (targ->monsterinfo.commander->monsterinfo.monster_used > 0)
                    targ->monsterinfo.commander->monsterinfo.monster_used--;
//              if ((g_showlogic) && (g_showlogic->value))
//                  gi.dprintf ("g_combat: freeing up black widow slot - %d used\n", targ->monsterinfo.commander->monsterinfo.monster_used);
            }
        }
        //rogue
        if ((!(targ->monsterinfo.aiflags & AI_GOOD_GUY)) && (!(targ->monsterinfo.aiflags & AI_DO_NOT_COUNT))) {
            level.killed_monsters++;
            if (coop->value && attacker->client)
                attacker->client->resp.score++;
            if (!M_UsesRogueBehavior(targ) && attacker &&
                !M_UsesRogueBehavior(attacker) && attacker->classname &&
                !strcmp(attacker->classname, "monster_medic"))
                targ->owner = attacker;
        }
    }

    if (targ->movetype == MOVETYPE_PUSH || targ->movetype == MOVETYPE_STOP || targ->movetype == MOVETYPE_NONE) {
        // doors, triggers, etc
        targ->die(targ, inflictor, attacker, damage, point);
        return;
    }

    if ((targ->svflags & SVF_MONSTER) && (targ->deadflag != DEAD_DEAD)) {
        targ->touch = NULL;
        monster_death_use(targ);
    }

    // A player who dies stops being a camera subject, and every
    // camera watching them has to be told before the body is turned into a
    // corpse -- afterwards there is nothing left to hand the next subject.
    if (G_IsOspRuleset())
        PlayerDied(targ);

    targ->die(targ, inflictor, attacker, damage, point);
}

/*
================
SpawnDamage
================
*/
static void SpawnDamage(int type, const vec3_t origin, const vec3_t normal, int damage)
{
    if (damage > 255)
        damage = 255;
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(type);
//  gi.WriteByte (damage);
    gi.WritePosition(origin);
    gi.WriteDir(normal);
    gi.multicast(origin, MULTICAST_PVS);
}

/*
============
T_Damage

targ        entity that is being damaged
inflictor   entity that is causing the damage
attacker    entity that caused the inflictor to damage targ
    example: targ=monster, inflictor=rocket, attacker=player

dir         direction of the attack
point       point at which the damage is being inflicted
normal      normal vector from that point
damage      amount of damage being inflicted
knockback   force to be applied against targ as a result of the damage

dflags      these flags are used to control how T_Damage works
    DAMAGE_RADIUS           damage was indirect (from a nearby explosion)
    DAMAGE_NO_ARMOR         armor does not protect from this damage
    DAMAGE_ENERGY           damage is from an energy based weapon
    DAMAGE_NO_KNOCKBACK     do not affect velocity, just view angles
    DAMAGE_BULLET           damage is from a bullet (used for ricochets)
    DAMAGE_NO_PROTECTION    kills godmode, armor, everything
============
*/
static int CheckPowerArmor(edict_t *ent, const vec3_t point, const vec3_t normal, int damage, int dflags)
{
    gclient_t   *client;
    int         save;
    int         power_armor_type;
    int         index;
    // Float, because `power_armor_screen` and `power_armor_shield` are
    // floats and the merge had left this an int with the two ratios hardcoded.
    // With the defaults the arithmetic is the int's -- 1.0 and 2.0 are what
    // it held -- given one truncation the int did implicitly: see the ETF
    // rifle's arm below.
    float       damagePerCell;
    int         pa_te_type;
    int         power;
    int         power_used;

    if (!damage)
        return 0;

    client = ent->client;

    if (dflags & (DAMAGE_NO_ARMOR | DAMAGE_NO_POWER_ARMOR))     // PGM
        return 0;

    index = 0;  // shut up gcc

    if (client) {
        power_armor_type = PowerArmorType(ent);
        if (power_armor_type != POWER_ARMOR_NONE) {
            index = ITEM_INDEX(FindItem("Cells"));
            power = client->pers.inventory[index];
        }
    } else if (ent->svflags & SVF_MONSTER) {
        power_armor_type = ent->monsterinfo.power_armor_type;
        power = ent->monsterinfo.power_armor_power;
    } else
        return 0;

    if (power_armor_type == POWER_ARMOR_NONE)
        return 0;
    if (!power)
        return 0;

    if (power_armor_type == POWER_ARMOR_SCREEN) {
        vec3_t      vec;
        float       dot;
        vec3_t      forward;

        // only works if damage point is in front
        AngleVectors(ent->s.angles, forward, NULL, NULL);
        VectorSubtract(point, ent->s.origin, vec);
        VectorNormalize(vec);
        dot = DotProduct(vec, forward);
        if (dot <= 0.3f)
            return 0;

        // Gated at the CALL, which is what donorgate.py asks of a tourney
        // surface reached from a spine file -- the accessor answers with the
        // donor's fixed value anyway, but a reader should not have to open it
        // to see which ruleset owns the number.
        damagePerCell = G_IsOspRuleset() ? OSP_powerArmorPerCell(true) : 1.0f;
        pa_te_type = TE_SCREEN_SPARKS;
        damage = damage / 3;
    } else {
        // CTF halves the power shield's efficiency -- "power armor is weaker in
        // CTF", the donor's own comment.  A balance decision that belongs to the
        // ruleset, so it is gated rather than taken globally.
        //
        // And tourney's `power_armor_shield` answers under RegularDM,
        // which is where upstream's `!m_mode` gate puts it.  Three rulesets,
        // three answers, and one of them is a cvar -- CTF's 1 first, because a
        // CTF server has no `m_mode` to be 0.
        damagePerCell = (G_Ruleset() == RULESET_CTF) ? 1.0f
                        : G_IsOspRuleset() ? OSP_powerArmorPerCell(false)
                        : 2.0f;
        pa_te_type = TE_SHIELD_SPARKS;
        damage = (2 * damage) / 3;
    }

    // etf rifle
    if (dflags & DAMAGE_NO_REG_ARMOR)
        save = (power * damagePerCell) / 2;
    else
        save = power * damagePerCell;

    if (!save)
        return 0;
    if (save > damage)
        save = damage;

    SpawnDamage(pa_te_type, point, normal, save);
    ent->powerarmor_framenum = level.framenum + 0.2f * BASE_FRAMERATE;

    // Ground Zero's int arithmetic truncated the quotient before doubling it,
    // so an odd `save` against the shield cost 2 * (save / 2) cells; done in
    // float the same line costs `save`, a cell more per odd flechette hit.
    // The cast puts the truncation back where it was.
    if (dflags & DAMAGE_NO_REG_ARMOR)
        power_used = (int)(save / damagePerCell) * 2;
    else
        power_used = save / damagePerCell;

    if (client)
        client->pers.inventory[index] -= power_used;
    else
        ent->monsterinfo.power_armor_power -= power_used;
    return save;
}

static int CheckArmor(edict_t *ent, const vec3_t point, const vec3_t normal, int damage, int te_sparks, int dflags, edict_t *attacker)
{
    gclient_t   *client;
    int         save;
    int         take;
    int         index;
    const gitem_t   *armor;

    if (!damage)
        return 0;

    client = ent->client;

    if (!client)
        return 0;

    // ROGUE - added DAMAGE_NO_REG_ARMOR for atf rifle
    if (dflags & (DAMAGE_NO_ARMOR | DAMAGE_NO_REG_ARMOR))
        return 0;

    index = ArmorIndex(ent);
    if (!index)
        return 0;

    armor = GetItemByIndex(index);

    if (dflags & DAMAGE_ENERGY)
        save = ceilf(((const gitem_armor_t *)armor->info)->energy_protection * damage);
    else
        save = ceilf(((const gitem_armor_t *)armor->info)->normal_protection * damage);
    if (save >= client->pers.inventory[index])
        save = client->pers.inventory[index];

    if (!save)
        return 0;

    take = save;

    // `armorprotect`, the armour half of RA2's friendly fire and a
    // per-arena SETTING rather than a dmflag -- 1 exempts anyone on your team
    // including yourself, 2 exempts a team-mate and leaves your own splash to
    // eat your armour, which is what makes a rocket jump cost something.  The
    // health half is in T_Damage.
    //
    // `save` is still returned when `take` is zeroed: the armour absorbs the
    // hit without being spent, which is the difference between "the shot does
    // nothing" and "the shot is free".  That is the donor's own shape.
    if (G_Ruleset() == RULESET_ARENA && attacker &&
        !(dflags & DAMAGE_NO_PROTECTION) && OnSameTeam(ent, attacker)) {
        int protect = arenas[ent->client->resp.context].armorprotect;

        if (protect == 1 || (protect == 2 && ent != attacker))
            take = 0;
    }

    client->pers.inventory[index] -= take;
    SpawnDamage(te_sparks, point, normal, take);

    return save;
}

static void M_ReactToDamage(edict_t *targ, edict_t *attacker, edict_t *inflictor)
{
    bool new_tesla;
    bool rogue_behavior;

    if (!(attacker->client) && !(attacker->svflags & SVF_MONSTER))
        return;

    rogue_behavior = M_UsesRogueBehavior(targ);

    /*
     * Tesla and the spawned-minion flags below describe a live relationship,
     * not the map's monster family.  A Carrier minion can exist under rogue 0,
     * so those state-driven effects intentionally stay available to it.
     */
    if ((inflictor) && (!strcmp(inflictor->classname, "tesla"))) {
        new_tesla = MarkTeslaArea(targ, inflictor);
        if (new_tesla)
            TargetTesla(targ, inflictor);
        return;
    }

    if (attacker == targ || attacker == targ->enemy)
        return;

    // if we are a good guy monster and our attacker is a player
    // or another good guy, do not get mad at them
    if (targ->monsterinfo.aiflags & AI_GOOD_GUY) {
        if (attacker->client || (attacker->monsterinfo.aiflags & AI_GOOD_GUY))
            return;
    }

//PGM
    // if we're currently mad at something a target_anger made us mad at, ignore
    // damage
    if (targ->enemy && targ->monsterinfo.aiflags & AI_TARGET_ANGER) {
        float   percentHealth;

        // make sure whatever we were pissed at is still around.
        if (targ->enemy->inuse) {
            percentHealth = (float)(targ->health) / (float)(targ->max_health);
            if (targ->enemy->inuse && percentHealth > 0.33f)
                return;
        }

        // remove the target anger flag
        targ->monsterinfo.aiflags &= ~AI_TARGET_ANGER;
    }
//PGM

    // Ground Zero's medic block, on its arm alone: id's and Xatrix's have
    // none.  A base medic shot off a corpse keeps its claim and AI_MEDIC,
    // turns on its attacker below, and ai_checkattack drops AI_MEDIC next
    // frame -- and the corpse stays claimed, id's leak, which is why id's shot
    // medic fights rather than going back to it (R-CORE-11f).
    if ((targ->enemy) && (targ->monsterinfo.aiflags & AI_MEDIC) &&
        rogue_behavior) {
        float percentHealth = (float)targ->health / targ->max_health;

        if (targ->enemy->inuse && percentHealth > 0.25f)
            return;
        cleanupHealTarget(targ->enemy);
        targ->monsterinfo.aiflags &= ~AI_MEDIC;
        // The Xatrix fixbot claims through `owner` under every flavour, and
        // cleanupHealTarget clears only `healer`, which left its corpse marked
        // for good once this block had dropped AI_MEDIC -- fixbot_FindDeadMonster
        // skips one with an owner.
        if (targ->enemy->owner == targ)
            targ->enemy->owner = NULL;
    }

    // we now know that we are not both good guys

    // if attacker is a client, get mad at them because he's good and we're not
    if (attacker->client) {
        targ->monsterinfo.aiflags &= ~AI_SOUND_TARGET;

        // this can only happen in coop (both new and old enemies are clients)
        // only switch if can't see the current enemy
        if (targ->enemy && targ->enemy->client) {
            if (visible(targ, targ->enemy)) {
                targ->oldenemy = attacker;
                return;
            }
            targ->oldenemy = targ->enemy;
        }
        targ->enemy = attacker;
        if (!(targ->monsterinfo.aiflags & AI_DUCKED))
            FoundTarget(targ);
        return;
    }

    // it's the same base (walk/swim/fly) type and a different classname and it's not a tank
    // (they spray too much), get mad at them
    // PMM
    // added medics to this
    // FIXME -
    // this really should be turned into an AI flag marking appropriate monsters as "don't shoot me"
    //   this also leads to the problem of tanks and medics being able to, at will, kill monsters with
    //   no chance of retaliation.  My vote is to make those monsters who are designed as "don't shoot me"
    //   such that they also ignore being shot by monsters as well
    /*
    if (((targ->flags & (FL_FLY|FL_SWIM)) == (attacker->flags & (FL_FLY|FL_SWIM))) &&
         (strcmp (targ->classname, attacker->classname) != 0) &&
         (strcmp(attacker->classname, "monster_tank") != 0) &&
         (strcmp(attacker->classname, "monster_supertank") != 0) &&
         (strcmp(attacker->classname, "monster_makron") != 0) &&
         (strcmp(attacker->classname, "monster_jorg") != 0) &&
         (strcmp(attacker->classname, "monster_carrier") != 0) &&
         (strncmp(attacker->classname, "monster_medic", 12) != 0) ) // this should get medics & medic_commanders
    */
    if (((targ->flags & (FL_FLY | FL_SWIM)) == (attacker->flags & (FL_FLY | FL_SWIM))) &&
        (strcmp(targ->classname, attacker->classname) != 0) &&
        !(attacker->monsterinfo.aiflags & AI_IGNORE_SHOTS) &&
        !(targ->monsterinfo.aiflags & AI_IGNORE_SHOTS) &&
        (rogue_behavior ||
         (strcmp(attacker->classname, "monster_tank") != 0 &&
          strcmp(attacker->classname, "monster_supertank") != 0 &&
          strcmp(attacker->classname, "monster_makron") != 0 &&
          strcmp(attacker->classname, "monster_jorg") != 0))) {
        if (targ->enemy && targ->enemy->client)
            targ->oldenemy = targ->enemy;
        targ->enemy = attacker;
        if (!(targ->monsterinfo.aiflags & AI_DUCKED))
            FoundTarget(targ);
    }
    // if they *meant* to shoot us, then shoot back
    else if (attacker->enemy == targ) {
        if (targ->enemy && targ->enemy->client)
            targ->oldenemy = targ->enemy;
        targ->enemy = attacker;
        if (!(targ->monsterinfo.aiflags & AI_DUCKED))
            FoundTarget(targ);
    }
    // otherwise get mad at whoever they are mad at (help our buddy) unless it is us!
    else if (attacker->enemy && attacker->enemy != targ) {
        if (targ->enemy && targ->enemy->client)
            targ->oldenemy = targ->enemy;
        targ->enemy = attacker->enemy;
        if (!(targ->monsterinfo.aiflags & AI_DUCKED))
            FoundTarget(targ);
    }
}

// Non-static: CTF's grapple asks the same question before hurting whoever it
// hit, so the linkage follows the call.
bool CheckTeamDamage(edict_t *targ, edict_t *attacker)
{
    // CTF: teammates cannot hurt each other at all.
    if (G_Ruleset() == RULESET_CTF && targ->client && attacker->client)
        if (targ->client->resp.ctf_team == attacker->client->resp.ctf_team &&
            targ != attacker)
            return true;

    // RA2 replaces this function outright with teamnum equality, and its
    // only caller there is the hook's damage tick, which this arm serves: a
    // team-mate on the end of your hook is not hurt by it.  T_Damage is this
    // tree's other caller and does not ask under arena -- RA2's T_Damage never
    // calls this, and its `healthprotect` block has already decided team
    // damage by then, `0` meaning a team-mate's health is hit.
    //
    // Asked through OnSameTeam(), which is this tree's one answer to "are these
    // two on a side together" and already carries arena's.
    if (G_Ruleset() == RULESET_ARENA)
        return targ->client && attacker->client && targ != attacker &&
               OnSameTeam(targ, attacker);

    //FIXME make the next line real and uncomment this block
    // if ((ability to damage a teammate == OFF) && (targ's team == attacker's team))
    return false;
}

void T_Damage(edict_t *targ, edict_t *inflictor, edict_t *attacker, const vec3_t dir, vec3_t point, const vec3_t normal, int damage, int knockback, int dflags, int mod)
{
    gclient_t   *client;
    int         take;
    int         save;
    int         asave;
    int         psave;
    int         te_sparks;
    int         sphere_notified;    // PGM

    // A freed or disconnected edict takes no damage.  ClientDisconnect leaves
    // `takedamage` set on the slot it empties, and several callers find
    // their target without asking whether it is still there -- the
    // Reckoning's misc_nuke, which walks every client slot, Ground Zero's
    // kamikaze flyer, the floater's zap, fire_hit -- so without this a hit on
    // a client who had just left ran player_die on the empty slot: a weapon
    // drop, an obituary and a relink for nobody.
    if (!targ->inuse)
        return;

    if (!targ->takedamage)
        return;

    // An attacker is an edict, never NULL, and this is where that becomes true.
    //
    // baseq2 leaves `activator` NULL on several paths into damage -- a door
    // that reverses because something blocked it passes `ent->activator`
    // (g_func.c), and nothing ever assigns that field on a func_door, so a
    // `func_door` whose targets include a `target_explosion` reaches
    // T_RadiusDamage with no attacker at all.  id's own T_Damage survived that
    // by accident: its single `attacker->client` read sits behind
    // `!(dflags & DAMAGE_RADIUS)`, which short-circuits on exactly the path
    // that produces the NULL.
    //
    // The accident does not survive the merge.  This function carries six
    // donors' arms and reads `attacker` at some twenty sites -- CTF's strength
    // tech and hurt-carrier bonus, tourney's runes and teams, RA2's arena
    // teams and score-by-damage, Ground Zero's DMGame hooks -- and most of them
    // dereference before testing.  Guarding them one at a time only moves the
    // crash to the next one: `CTFCheckHurtCarrier()` below and
    // `M_ReactToDamage()` (id's own) are both unconditional on every ruleset,
    // and between them they cover both kinds of thing a door can crush.
    //
    // So the NULL is answered once, here, rather than twenty times downstream.
    // `world` is g_edicts[0]; its `client` is NULL, so every `attacker->client`
    // test still answers exactly what the missing attacker meant, and
    // MOD_EXPLOSIVE already routes the obituary through the no-attacker arm.
    // R-SEC-10.
    if (!attacker)
        attacker = world;

    if (IG_HazardRescue(targ, mod)) // IG: lava and pit rescue (IG-33)
        return;

    sphere_notified = false;        // PGM

    // easy mode takes half damage
    if (skill->value == 0 && deathmatch->value == 0 && targ->client) {
        damage *= 0.5f;
        if (!damage)
            damage = 1;
    }

    // friendly fire avoidance
    // if enabled you can't hurt teammates (but you can hurt yourself)
    // knockback still occurs
    if (!G_IsOspRuleset() && (targ != attacker) &&
        ((deathmatch->value &&
          ((int)(dmflags->value) & (DF_MODELTEAMS | DF_SKINTEAMS))) ||
         (coop->value && targ->client))) {
        if (OnSameTeam(targ, attacker)) {
            // PMM - nukes kill everyone
            if (((int)(dmflags->value) & DF_NO_FRIENDLY_FIRE) && (mod != MOD_NUKE))
                damage = 0;
            else
                mod |= MOD_FRIENDLY_FIRE;
        }
    }
    if (G_Ruleset() == RULESET_ARENA && attacker->client && (attacker != targ))
        targ->enemy = attacker;

    // Tourney decides friendly fire and self damage per TEAM and per
    // match mode rather than from dmflags, because both are things a referee
    // changes mid-match.  The donor deleted baseq2's dmflags friendly-fire arm,
    // so it remains available to every other ruleset but not to OSP.
    if (G_IsOspRuleset() && targ->client) {
        // A client who has not finished entering is not in the match yet, and
        // is where the donor returns rather than damaging.
        if (targ->client->resp.osp_entered != ENTERED_ENTERED)
            return;

        if (OSP_IsTeams() && targ != attacker && attacker->client &&
            targ->client->resp.team == attacker->client->resp.team) {
            if (!OSP_teamFriendlyFire(targ->client->resp.team) &&
                !(dflags & DAMAGE_NO_PROTECTION))
                damage = 0;
            else
                mod |= MOD_FRIENDLY_FIRE;
        }

        if (targ == attacker) {
            if (OSP_IsTeams()) {
                if (!OSP_teamSelfDamage(targ->client->resp.team))
                    damage = 0;
            } else if (!(int)ffa_hurtself->value) {
                damage = 0;
            }
        }
    }

    meansOfDeath = mod;

    // Tourney's strength rune multiplies the damage the carrier deals, which
    // is why it reads the attacker and runs before any of the target's
    // reductions.  A no-op unless the rune set is on and the attacker has it,
    // in the same shape as CTFApplyStrength below.
    if (G_IsOspRuleset() && (rune_stat & RUNE_STRENGTH)) {
        psave = damage;
        damage = OSP_runesApplyStrength(attacker, damage);
        if (psave != damage)
            knockback = OSP_runesApplyStrength(attacker, knockback);
    }

//ROGUE
    // allow the deathmatch game to change values
    if (G_UsesRogueGameRules()) {
        if (DMGame.ChangeDamage)
            damage = DMGame.ChangeDamage(targ, attacker, damage, mod);
        if (DMGame.ChangeKnockback)
            knockback = DMGame.ChangeKnockback(targ, attacker, knockback, mod);

        if (!damage)
            return;
    }
//ROGUE

    client = targ->client;

    // PMM - defender sphere takes half damage
    // ...a sphere still there and still theirs, not a reused slot whose
    // spawnflags happen to be 1 (G_OwnedSphere).
    if ((client) && (G_OwnedSphere(targ)) && (client->owned_sphere->spawnflags == 1)) {
        damage *= 0.5f;
        if (!damage)
            damage = 1;
    }

    if (dflags & DAMAGE_BULLET)
        te_sparks = TE_BULLET_SPARKS;
    else
        te_sparks = TE_SPARKS;

// bonus damage for suprising a monster
    if (!(dflags & DAMAGE_RADIUS) && (targ->svflags & SVF_MONSTER) && (attacker->client) && (!targ->enemy) && (targ->health > 0))
        damage *= 2;

    // CTF strength tech.  A no-op without the tech, so no gate: CTFApplyStrength
    // returns its argument when the attacker holds nothing.  "Holds nothing"
    // and "is not there" are different states, and only the first one is this
    // function's to answer -- the second is answered once at the top (R-SEC-10),
    // because a ruleset gate here would have left the identical NULL to
    // CTFCheckHurtCarrier() and M_ReactToDamage() further down.
    damage = CTFApplyStrength(attacker, damage);

    if (targ->flags & FL_NO_KNOCKBACK)
        knockback = 0;

// figure momentum add
    if (!(dflags & DAMAGE_NO_KNOCKBACK)) {
        if ((knockback) && (targ->movetype != MOVETYPE_NONE) && (targ->movetype != MOVETYPE_BOUNCE) && (targ->movetype != MOVETYPE_PUSH) && (targ->movetype != MOVETYPE_STOP)) {
            vec3_t  kvel;
            float   mass;

            if (targ->mass < 50)
                mass = 50;
            else
                mass = targ->mass;

            VectorNormalize2(dir, kvel);

            if (targ->client  && attacker == targ)
                VectorScale(kvel, 1600.0f * (float)knockback / mass, kvel);  // the rocket jump hack...
            else
                VectorScale(kvel, 500.0f * (float)knockback / mass, kvel);

            VectorAdd(targ->velocity, kvel, targ->velocity);
        }
    }

    take = damage;
    save = 0;

    // check for godmode
    if ((targ->flags & FL_GODMODE) && !(dflags & DAMAGE_NO_PROTECTION)) {
        take = 0;
        save = damage;
        SpawnDamage(te_sparks, point, normal, save);
    }

    // check for invincibility
    //
    // Tourney's `client_protect` is the second disjunct: `resp.osp_r23c` is a
    // frame number OSP_seedPlayer sets to `client_protect` seconds ahead when a
    // player spawns into plain deathmatch with the blaster, and it makes them
    // untouchable until it passes or they pick something up, fire, hook or
    // `kill`.  Carrying the
    // shell in p_view.c without this test left a protected player glowing and
    // taking full damage, which is the one state the feature must not produce.
    //
    // MOD_TRAP is Xatrix's exemption from the invulnerability POWERUP and stays
    // attached to it; spawn protection is not a powerup and is not exempted.
    if (client && !(dflags & DAMAGE_NO_PROTECTION) &&
        ((client->invincible_framenum > level.framenum && mod != MOD_TRAP) ||
         (G_IsOspRuleset() && client->resp.osp_r23c > level.framenum))) {
        if (targ->pain_debounce_framenum < level.framenum) {
            gi.sound(targ, CHAN_ITEM, gi.soundindex("items/protect4.wav"), 1, ATTN_NORM, 0);
            targ->pain_debounce_framenum = level.framenum + 2 * BASE_FRAMERATE;
        }
        take = 0;
        save = damage;
    }
    // ROGUE
    // check for monster invincibility
    if (((targ->svflags & SVF_MONSTER) && targ->monsterinfo.invincible_framenum > level.framenum) && !(dflags & DAMAGE_NO_PROTECTION)) {
        if (targ->pain_debounce_framenum < level.framenum) {
            gi.sound(targ, CHAN_ITEM, gi.soundindex("items/protect4.wav"), 1, ATTN_NORM, 0);
            targ->pain_debounce_framenum = level.framenum + 2 * BASE_FRAMERATE;
        }
        take = 0;
        save = damage;
    }
    // ROGUE

    // CTF's DF_ARMOR_PROTECT: with the dmflag set, a teammate's shot does not
    // eat your armour either.  Gated on the ruleset because the dmflags bit
    // (0x40000) is Ground Zero's DF_NO_STACK_DOUBLE everywhere else, and
    // G_RogueDMFlag gives it to Threewave under `ctf`.
    if (G_Ruleset() == RULESET_CTF && targ->client && attacker->client &&
        targ->client->resp.ctf_team == attacker->client->resp.ctf_team &&
        targ != attacker && ((int)dmflags->value & DF_ARMOR_PROTECT)) {
        psave = asave = 0;
    } else {
        psave = CheckPowerArmor(targ, point, normal, take, dflags);
        take -= psave;

        asave = CheckArmor(targ, point, normal, take, te_sparks, dflags, attacker);
        take -= asave;
    }

    //treat cheat/powerup savings the same as armor
    asave += save;

// ROGUE - this option will do damage both to the armor and person. originally for DPU rounds
    //
    // Straight after the armour, which is Ground Zero's own order -- its
    // CheckArmor, its team-damage return, then this -- and so ahead of the
    // reductions the other donors put after the armour: RA2's healthprotect,
    // CTF's resistance tech and tourney's runes now apply to the hit this
    // restores, where below them it undid every one.  `save` is what the
    // protections above refused -- godmode, the invulnerability powerup,
    // tourney's spawn protection, a monster's invincibility -- so a target any
    // of them covers stays covered; Ground Zero's guard restated the first two
    // and had no others to know about.
    if ((dflags & DAMAGE_DESTROY_ARMOR) && !save &&
        !(dflags & DAMAGE_NO_PROTECTION))
        take = damage;
// ROGUE

    // `healthprotect`, the health half of RA2's friendly fire, in
    // the donor's own position -- after the armour has had its say and before
    // anything is taken off.  1 means nobody on your team takes health off you
    // and OnSameTeam answers true for yourself, so that covers your own splash
    // too; 2 exempts only a team-mate.  Both are per-arena settings from
    // arena.cfg, defaulting to armorprotect 2 / healthprotect 1.
    //
    // This does not replace baseq2's dmflags friendly-fire arm at the top of
    // the function: that is a different rule with a different
    // switch, and under arena its dmflags gate is off, so the two never both
    // fire.  meansOfDeath is rewritten rather than only `mod`, because
    // colosseum publishes it before this point and Killed() reads the global.
    //
    // Its first arm is RA2's answer to a flagged aimbot, which is where RA2
    // has it (`rocketarena2@99f8bb2` g_combat.c): the damage lands on the
    // attacker.  The victim's armour has already paid, and the attacker scores
    // nothing for the rest, because score-by-damage asks for a victim who is
    // not the attacker.  `resp.isbot` is RA_ZBotSample's verdict or the port
    // the client connected from, and the sampler watches Gladiator bots too,
    // whose aim can snap the way a ZBot's does -- so the redirect is for a
    // cheating client and never for this library's own bots.
    if (G_Ruleset() == RULESET_ARENA && attacker->client &&
        attacker->client->resp.isbot && !(attacker->flags & FL_BOTCLIENT)) {
        client = attacker->client;
        targ = attacker;
    } else if (G_Ruleset() == RULESET_ARENA && targ->client &&
               !(dflags & DAMAGE_NO_PROTECTION) && OnSameTeam(targ, attacker)) {
        int protect = arenas[targ->client->resp.context].healthprotect;

        if (protect == 1 || (protect == 2 && targ != attacker))
            return;
        mod |= MOD_FRIENDLY_FIRE;
        meansOfDeath = mod;
    }

    // CTF resistance tech.  A no-op without it, like the strength tech above.
    take = CTFApplyResistance(targ, take);

    // Tourney's equivalent pair, and they are one block in the donor because
    // vampire is fed by what resistance let through: the attacker heals from
    // the damage that actually landed, capped at 40 so that a gib does not pay
    // out the overkill.
    if (G_IsOspRuleset() && (rune_stat & (RUNE_RESIST | RUNE_VAMPIRE))) {
        take = OSP_runesApplyResistance(targ, take);
        if (targ != attacker)
            OSP_runesApplyVampire(attacker,
                                  targ->health - take < -40 ? 40 : take);
    }

    // team damage avoidance.  Not asked under arena: the healthprotect block
    // above is arena's answer, and asked here the arena arm would return true
    // for every team-mate, so `healthprotect 0` -- "Damage all", which
    // arena.cfg sets for ra2map8 and ra2map22 -- could only ever take armour.
    if (!(dflags & DAMAGE_NO_PROTECTION) && G_Ruleset() != RULESET_ARENA &&
        CheckTeamDamage(targ, attacker))
        return;

    // CTF: hurting a flag carrier's escort earns the carrier's killer a bonus
    // later.  Records the fact; the scoring happens in CTFFragBonuses.
    //
    // Gated, where the donor's call is not, and the gate is this project's
    // decision rather than the merge's (R-CTF-10).  The only reader of
    // `ctf_lasthurtcarrier` is CTFFragBonuses, which returns before reaching it
    // unless `resp.ctf_team` is a real team, so outside ctf this call already
    // wrote a field nobody read -- the donor could leave it ungated because its
    // library only ever ran CTF, and this one runs seven rulesets.
    if (G_Ruleset() == RULESET_CTF)
        CTFCheckHurtCarrier(targ, attacker);

    // Tourney's accuracy table, credited once, here, rather than at fifteen
    // sites across g_weapon.c and g_combat.c -- see src/tourney/osp_acc.c for
    // what that changes and why.  This is the point every one of those sites
    // was feeding: `take` is the damage that survived armour, powerups and the
    // team rules, which is what the report means by damage given and taken.
    if (G_IsOspRuleset())
        OSP_accDamage(targ, inflictor, attacker, mod, take);

    // Who hurt a bot, and how, for the Quake III botlib's hit chats (R-BOT-35):
    // here, past godmode, the protections and the team rules, which is where
    // Quake III's own G_Damage records `lasthurt_client` -- a hit the armour
    // took whole still counts, one the rules refused does not.  A record and
    // nothing else: no ruleset's damage reads it, and a target that is not a
    // bot returns at once.
    BotClientHurt(targ, attacker, mod);

    // ...and the same point for `sv botstats` (R-BOT-36), which counts `take`
    // as tourney's accuracy table does: what reached the health.
    BotStatsHurt(targ, attacker, mod, take);

// do the damage
    if (take) {
        // Three damage-effect rules union here: baseq2's blood,
        // Xatrix's green gekk blood, and Ground Zero's mechanical sparks and
        // chainfist extra blood.  They compose -- each tests a different thing
        // about the target or the weapon -- so no gate is needed, only ordering
        // from most specific to least.
        if (targ->flags & FL_MECHANICAL) {              // ROGUE
            SpawnDamage(TE_ELECTRIC_SPARKS, point, normal, take);
        } else if ((targ->svflags & SVF_MONSTER) || (client)) {
            if (strcmp(targ->classname, "monster_gekk") == 0)   // XATRIX
                SpawnDamage(TE_GREENBLOOD, point, normal, take);
            else if (mod == MOD_CHAINFIST)              // ROGUE
                SpawnDamage(TE_MOREBLOOD, point, normal, 255);
            else
                SpawnDamage(TE_BLOOD, point, normal, take);
        } else
            SpawnDamage(te_sparks, point, normal, take);
//PGM

        // RA2's score-by-damage, a per-arena setting.  Scored before the
        // health is applied, because the points are what this hit actually took
        // off rather than what it asked for.
        if (G_Ruleset() == RULESET_ARENA &&
            targ->client && attacker->client && (attacker != targ) &&
            !OnSameTeam(targ, attacker) &&
            arenas[attacker->client->resp.context].scorebydamage) {
            int hit = targ->health < take ? targ->health : take;
            int points = (asave < 0 ? 0 : asave) + (hit < 0 ? 0 : hit);

            attacker->client->resp.damagedealt += points > 500 ? 100 : points;
            attacker->client->resp.score = attacker->client->resp.damagedealt / 100;

            RA2_Stats_Set(arenas[attacker->client->resp.context].stats,
                          attacker - g_edicts, RA2_STAT_SCORE,
                          attacker->client->resp.score);
        }

        // CTF match setup freezes the players while captains pick teams, so no
        // damage lands.  CTFMatchSetup() is false in every other ruleset.
        if (!CTFMatchSetup())
            targ->health = targ->health - take;
        IG_FightDamage(targ, attacker, take); // IG: fights started, in the igstats window (B1)

//PGM - spheres need to know who to shoot at
        // (only their own, alive: G_OwnedSphere -- a reused slot's `pain` is
        // somebody else's)
        if (client && G_OwnedSphere(targ)) {
            sphere_notified = true;
            if (client->owned_sphere->pain)
                client->owned_sphere->pain(client->owned_sphere, attacker, 0, 0);
        }
//PGM

        if (targ->health <= 0) {
            if ((targ->svflags & SVF_MONSTER) || (client))
                targ->flags |= FL_NO_KNOCKBACK;
            Killed(targ, inflictor, attacker, take, point);
            return;
        }
    }

//PGM - spheres need to know who to shoot at
    if (!sphere_notified) {
        if (client && G_OwnedSphere(targ)) {
            sphere_notified = true;
            if (client->owned_sphere->pain)
                client->owned_sphere->pain(client->owned_sphere, attacker, 0, 0);
        }
    }
//PGM

    if (targ->svflags & SVF_MONSTER) {
        M_ReactToDamage(targ, attacker, inflictor);
        // PMM - fixme - if anyone else but the medic ever uses AI_MEDIC, check for it here instead
        // of in the medic's pain function
        if (!(targ->monsterinfo.aiflags & AI_DUCKED) && (take)) {
            targ->pain(targ, attacker, knockback, take);
            // nightmare mode monsters don't go into pain frames often
            if (skill->value == 3)
                targ->pain_debounce_framenum = level.framenum + 5 * BASE_FRAMERATE;
        }
    } else if (client) {
        if (!(targ->flags & FL_GODMODE) && (take) && !CTFMatchSetup())
            targ->pain(targ, attacker, knockback, take);
    } else if (take) {
        if (targ->pain)
            targ->pain(targ, attacker, knockback, take);
    }

    // add to the damage inflicted on a player this frame
    // the total will be turned into screen blends and view angle kicks
    // at the end of the frame
    if (client) {
        client->damage_parmor += psave;
        client->damage_armor += asave;
        client->damage_blood += take;
        client->damage_knockback += knockback;
        VectorCopy(point, client->damage_from);
    }
}

/*
============
T_RadiusDamage
============
*/
void T_RadiusDamage(edict_t *inflictor, edict_t *attacker, float damage, edict_t *ignore, float radius, int mod)
{
    float   points;
    edict_t *ent = NULL;
    vec3_t  v;
    vec3_t  dir;

    while ((ent = findradius(ent, inflictor->s.origin, radius)) != NULL) {
        if (ent == ignore)
            continue;
        if (!ent->takedamage)
            continue;

        VectorAvg(ent->mins, ent->maxs, v);
        VectorAdd(ent->s.origin, v, v);
        VectorSubtract(inflictor->s.origin, v, v);
        points = damage - 0.5f * VectorLength(v);
        if (ent == attacker)
            points = points * 0.5f;
        if (points > 0) {
            if (CanDamage(ent, inflictor)) {
                VectorSubtract(ent->s.origin, inflictor->s.origin, dir);
                T_Damage(ent, inflictor, attacker, dir, inflictor->s.origin, vec3_origin, (int)points, (int)points, DAMAGE_RADIUS, mod);
            }
        }
    }
}

// **********************
// ROGUE

/*
============
T_RadiusNukeDamage

Like T_RadiusDamage, but ignores walls (skips CanDamage check, among others)
// up to KILLZONE radius, do 10,000 points
// after that, do damage linearly out to KILLZONE2 radius
============
*/

void T_RadiusNukeDamage(edict_t *inflictor, edict_t *attacker, float damage, edict_t *ignore, float radius, int mod)
{
    float   points;
    edict_t *ent = NULL;
    vec3_t  v;
    vec3_t  dir;
    float   len;
    float   killzone, killzone2;
    trace_t tr;
    float   dist;
    int     i;

    killzone = radius;
    killzone2 = radius * 2.0f;

    while ((ent = findradius(ent, inflictor->s.origin, killzone2)) != NULL) {
// ignore nobody
        if (ent == ignore)
            continue;
        if (!ent->takedamage)
            continue;
        if (!ent->inuse)
            continue;
        if (!(ent->client || (ent->svflags & SVF_MONSTER) || (ent->svflags & SVF_DAMAGEABLE)))
            continue;

        VectorAdd(ent->mins, ent->maxs, v);
        VectorMA(ent->s.origin, 0.5f, v, v);
        VectorSubtract(inflictor->s.origin, v, v);
        len = VectorLength(v);
        if (len <= killzone) {
            if (ent->client)
                ent->flags |= FL_NOGIB;
            points = 10000;
        } else if (len <= killzone2)
            points = (damage / killzone) * (killzone2 - len);
        else
            points = 0;
//      points = damage - 0.005 * len*len;
//      if (ent == attacker)
//          points = points * 0.5;
//      if ((g_showlogic) && (g_showlogic->value))
//      {
//          if (!(strcmp(ent->classname, "player")))
//              gi.dprintf ("dist = %2.2f doing %6.0f damage to %s\n", len, points, inflictor->teammaster->client->pers.netname);
//          else
//              gi.dprintf ("dist = %2.2f doing %6.0f damage to %s\n", len, points, ent->classname);
//      }
        if (points > 0) {
//          if (CanDamage (ent, inflictor))
//          {
            if (ent->client)
                ent->client->nuke_framenum = level.framenum + 20;
            VectorSubtract(ent->s.origin, inflictor->s.origin, dir);
            T_Damage(ent, inflictor, attacker, dir, inflictor->s.origin, vec3_origin, (int)points, (int)points, DAMAGE_RADIUS, mod);
            // FL_NOGIB is for the death this hit causes, and player_die --
            // its only reader -- has run inside T_Damage by now.  A survivor
            // (invulnerable, god-moded, spawn-protected) kept it until their
            // next death that should gib, which then threw no gibs.
            if (ent->client)
                ent->flags &= ~FL_NOGIB;
//          }
        }
    }
    // cycle through players
    //
    // Every client slot, stepping past the ones with nothing to do.  Ground
    // Zero's loop ended at the first slot that failed its test -- an empty one,
    // or a player the damage pass above had already flashed -- so nobody after
    // it was flashed at all (upstream q2pro and gladq2_src have it the same).
    for (i = 1; i <= game.maxclients; i++) {
        ent = g_edicts + i;
        if (!ent->inuse || !ent->client ||
            ent->client->nuke_framenum == level.framenum + 20)
            continue;
        tr = gi.trace(inflictor->s.origin, NULL, NULL, ent->s.origin, inflictor, MASK_SOLID);
        if (tr.fraction == 1.0f) {
//          if ((g_showlogic) && (g_showlogic->value))
//              gi.dprintf ("Undamaged player in LOS with nuke, flashing!\n");
            ent->client->nuke_framenum = level.framenum + 20;
        } else {
            dist = realrange(ent, inflictor);
            if (dist < 2048)
                ent->client->nuke_framenum = max(ent->client->nuke_framenum, level.framenum + 15);
            else
                ent->client->nuke_framenum = max(ent->client->nuke_framenum, level.framenum + 10);
        }
    }
}

/*
============
T_RadiusClassDamage

Like T_RadiusDamage, but ignores anything with classname=ignoreClass
============
*/
void T_RadiusClassDamage(edict_t *inflictor, edict_t *attacker, float damage, char *ignoreClass, float radius, int mod)
{
    float   points;
    edict_t *ent = NULL;
    vec3_t  v;
    vec3_t  dir;

    while ((ent = findradius(ent, inflictor->s.origin, radius)) != NULL) {
        if (ent->classname && !strcmp(ent->classname, ignoreClass))
            continue;
        if (!ent->takedamage)
            continue;

        VectorAdd(ent->mins, ent->maxs, v);
        VectorMA(ent->s.origin, 0.5f, v, v);
        VectorSubtract(inflictor->s.origin, v, v);
        points = damage - 0.5f * VectorLength(v);
        if (ent == attacker)
            points = points * 0.5f;
        if (points > 0) {
            if (CanDamage(ent, inflictor)) {
                VectorSubtract(ent->s.origin, inflictor->s.origin, dir);
                T_Damage(ent, inflictor, attacker, dir, inflictor->s.origin, vec3_origin, (int)points, (int)points, DAMAGE_RADIUS, mod);
            }
        }
    }
}

// ROGUE
// ********************
