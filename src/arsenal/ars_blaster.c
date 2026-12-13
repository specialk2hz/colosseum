/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_blaster.c -- key 1, gun 1: the blaster (first prototype, 2026-12-11).
// Only under `arsenal 1`; with it off, or with "blaster" in `arsenal_off`, the blaster is the fork's, untouched.
//
// Primary: a burst of ARS_BOLTS bolts, each on its own press with no wait between them (held: one think apart),
// then a pause; and the bolts bounce off walls
// (ARS_BlasterThink / ARS_BlasterShot in p_weapon.c, ARS_BoltBounce in blaster_touch).
// Alt-fire (the +use button, client side `bind mouse2 +use`): hold to charge for as long as wanted,
// release to fire one shockwave bolt.  Where it lands it throws the shooter hard (a blast jump), gives
// everyone else only a nudge, does little damage, and scatters small bolts that bounce too.
// The charge shows on the shared gauge (ARS_Gauge, drawn by ars_select.c's layout).
//
// Every number below is a draft to change after play.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define ARS_BOLT_BOUNCES    2       // wall bounces a primary bolt gets
#define ARS_BOLT_SPEED      1500    // the stock bolt flies at 1000
#define ARS_BOLTS           3       // bolts in a burst before the pause
#define ARS_TAP_PAUSE       0.6f    // seconds from the last bolt until the burst is back

#define ARS_CHARGE_TIME     1.0f    // seconds of holding for a full charge
#define ARS_CHARGE_MIN      0.25f   // a tap fires this much
#define ARS_SHOCK_DELAY     0.5f    // seconds between two shockwave bolts
#define ARS_SHOCK_SPEED     900
#define ARS_SHOCK_RADIUS    220.0f  // reach of the push
#define ARS_SHOCK_SELF      850.0f  // push on the shooter at full charge, point blank (units/s)
#define ARS_SHOCK_OTHERS    320.0f  // push on anyone else: a nudge, the tractor beam stays the mover
#define ARS_SHOCK_DAMAGE    35      // direct hit at full charge: three kill a player at 100 health
#define ARS_SHOCK_SPLASH    25      // near miss at full charge, fading to nothing at the reach; never on the shooter
#define ARS_SHOCK_SPLASHR   170.0f  // reach of the splash
#define ARS_SCATTER_MAX     6       // small bolts out of a full charge burst
#define ARS_SCATTER_DAMAGE  5

typedef struct {
    bool    charging;
    int     start;      // level.framenum when the button went down
    int     next;       // no new charge before this framenum
    int     shots;      // bolts of the burst used
    int     last;       // framenum of the last primary bolt
} ars_blaster_t;

static ars_blaster_t ars_bl[MAX_CLIENTS];

void blaster_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);    // g_weapon.c
void ars_shock_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);

// A bolt that behaves as the stock one (blaster_touch owns the hit), with a count of bounces used.
// Colour without new files: the flag effects give a blue (or red) light and trail, the shell tints the bolt.
static edict_t *ARS_SpawnBolt(edict_t *owner, vec3_t start, vec3_t dir, int damage, int bounced)
{
    edict_t *bolt = G_Spawn();

    VectorNormalize(dir);
    bolt->svflags = SVF_DEADMONSTER;
    VectorCopy(start, bolt->s.origin);
    VectorCopy(start, bolt->s.old_origin);
    vectoangles(dir, bolt->s.angles);
    VectorScale(dir, ARS_BOLT_SPEED, bolt->velocity);
    bolt->movetype = MOVETYPE_FLYMISSILE;
    bolt->clipmask = MASK_SHOT;
    bolt->solid = SOLID_BBOX;
    bolt->s.effects |= EF_FLAG2 | EF_COLOR_SHELL;      // blue
    bolt->s.renderfx |= RF_NOSHADOW | RF_SHELL_BLUE;
    VectorClear(bolt->mins);
    VectorClear(bolt->maxs);
    bolt->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
    bolt->s.sound = gi.soundindex("misc/lasfly.wav");
    bolt->owner = owner;
    bolt->touch = blaster_touch;
    bolt->nextthink = level.framenum + 2 * BASE_FRAMERATE;
    bolt->think = G_FreeEdict;
    bolt->dmg = damage;
    bolt->count = bounced;
    bolt->classname = "bolt";
    gi.linkentity(bolt);
    return bolt;
}

// Blaster_Fire asks for the primary bolt: faster than stock and blue.  False = arsenal is off.
bool ARS_FireBolt(edict_t *ent, vec3_t start, vec3_t dir, int damage)
{
    edict_t *bolt;
    trace_t tr;

    if (!ARS_GunOn("blaster"))
        return false;
    bolt = ARS_SpawnBolt(ent, start, dir, damage, 0);
    tr = gi.trace(ent->s.origin, NULL, NULL, bolt->s.origin, bolt, MASK_SHOT);
    if (tr.fraction < 1.0f) {   // muzzle in a wall or a player, as the stock bolt handles it
        VectorMA(bolt->s.origin, -10, dir, bolt->s.origin);
        bolt->touch(bolt, tr.ent, NULL, NULL);
    }
    return true;
}

// blaster_touch asks: does this bolt bounce here?  True = handled, the old bolt is gone.
// The engine would slide a missile along the wall whatever velocity the touch leaves it, so the
// bounce is a new bolt leaving the wall.
bool ARS_BoltBounce(edict_t *self, edict_t *other, cplane_t *plane)
{
    vec3_t dir, start;
    float dot;

    if (!ARS_GunOn("blaster") || (self->spawnflags & 1) || !plane || other->takedamage)
        return false;   // off, a hyperblaster bolt, the muzzle-in-wall case, or something to hurt
    if (!self->owner || !self->owner->client || self->count >= ARS_BOLT_BOUNCES)
        return false;
    if (VectorNormalize2(self->velocity, dir) < 1)
        return false;
    dot = DotProduct(dir, plane->normal);
    if (dot >= 0)
        return false;
    VectorMA(dir, -2 * dot, plane->normal, dir);
    VectorMA(self->s.origin, 1, plane->normal, start);

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_BLASTER);   // not TE_BLUEHYPERBLASTER: the client reads that one as two positions,
    gi.WritePosition(self->s.origin);   // so a direction byte after it breaks the message and drops the client
    gi.WriteDir(plane->normal);
    gi.multicast(self->s.origin, MULTICAST_PVS);

    ARS_SpawnBolt(self->owner, start, dir, self->dmg, self->count + 1);
    G_FreeEdict(self);
    return true;
}

// The burst: push, a little damage, small bolts.
static void ARS_ShockBurst(edict_t *self, edict_t *other, cplane_t *plane)
{
    edict_t *owner = self->owner, *e = NULL;
    float charge = self->dmg_radius;    // 0..1, carried on the bolt
    vec3_t org, dir, centre, normal;
    float dist, push;
    int i, n;

    if (plane)
        VectorCopy(plane->normal, normal);
    else if (VectorNormalize2(self->velocity, normal) > 0)
        VectorInverse(normal);
    else
        VectorSet(normal, 0, 0, 1);
    VectorMA(self->s.origin, 8, normal, org);

    if (other && other->takedamage)
        T_Damage(other, self, owner, self->velocity, self->s.origin, normal,
                 (int)(ARS_SHOCK_DAMAGE * charge + 0.5f), 0, DAMAGE_ENERGY, MOD_BLASTER);

    while ((e = findradius(e, org, ARS_SHOCK_RADIUS)) != NULL) {
        if (!e->client || e->health < 1 || !e->inuse || !CanDamage(e, self))
            continue;
        VectorMA(e->s.origin, 0.5f, e->mins, centre);
        VectorMA(centre, 0.5f, e->maxs, centre);
        VectorSubtract(centre, org, dir);
        dist = VectorNormalize(dir);
        if (dist >= ARS_SHOCK_RADIUS)
            continue;
        push = (e == owner ? ARS_SHOCK_SELF : ARS_SHOCK_OTHERS) * charge * (1.0f - dist / ARS_SHOCK_RADIUS);
        VectorMA(e->velocity, push, dir, e->velocity);
        if (e != owner && e != other && dist < ARS_SHOCK_SPLASHR)   // the one hit directly has had its damage
            T_Damage(e, self, owner, dir, centre, vec3_origin,
                     (int)(ARS_SHOCK_SPLASH * charge * (1.0f - dist / ARS_SHOCK_SPLASHR) + 0.5f), 0,
                     DAMAGE_ENERGY | DAMAGE_RADIUS, MOD_BLASTER);
        if (e->velocity[2] > 0)
            e->groundentity = NULL;
    }

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_PLAIN_EXPLOSION);
    gi.WritePosition(org);
    gi.multicast(org, MULTICAST_PHS);

    n = (int)(ARS_SCATTER_MAX * charge + 0.5f);
    for (i = 0; i < n && owner && owner->inuse; i++) {
        dir[0] = normal[0] + crandom();
        dir[1] = normal[1] + crandom();
        dir[2] = normal[2] + crandom();
        ARS_SpawnBolt(owner, org, dir, ARS_SCATTER_DAMAGE, ARS_BOLT_BOUNCES - 1);
    }
}

void ars_shock_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    if (other == self->owner || !other->solid)
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        G_FreeEdict(self);
        return;
    }
    if (self->owner && self->owner->client)
        PlayerNoise(self->owner, self->s.origin, PNOISE_IMPACT);
    ARS_ShockBurst(self, other, plane);
    G_FreeEdict(self);
}

static void ARS_FireShock(edict_t *ent, float charge)
{
    gclient_t *cl = ent->client;
    vec3_t forward, right, start, offset;
    edict_t *bolt;
    trace_t tr;

    AngleVectors(cl->v_angle, forward, right, NULL);
    VectorSet(offset, 24, 8, ent->viewheight - 8);
    P_ProjectSource(cl, ent->s.origin, offset, forward, right, start);

    VectorScale(forward, -3, cl->kick_origin);
    cl->kick_angles[0] = -2 - 3 * charge;

    bolt = G_Spawn();
    bolt->svflags = SVF_DEADMONSTER;
    VectorCopy(start, bolt->s.origin);
    VectorCopy(start, bolt->s.old_origin);
    vectoangles(forward, bolt->s.angles);
    VectorScale(forward, ARS_SHOCK_SPEED, bolt->velocity);
    bolt->movetype = MOVETYPE_FLYMISSILE;
    bolt->clipmask = MASK_SHOT;
    bolt->solid = SOLID_BBOX;
    bolt->s.effects |= EF_FLAG1 | EF_COLOR_SHELL;      // red, to tell it from the blue primary
    bolt->s.renderfx |= RF_NOSHADOW | RF_SHELL_RED;
    VectorClear(bolt->mins);
    VectorClear(bolt->maxs);
    bolt->s.modelindex = gi.modelindex("models/objects/laser/tris.md2");
    bolt->s.sound = gi.soundindex("misc/lasfly.wav");
    bolt->owner = ent;
    bolt->touch = ars_shock_touch;
    bolt->nextthink = level.framenum + 3 * BASE_FRAMERATE;
    bolt->think = G_FreeEdict;
    bolt->dmg_radius = charge;
    bolt->classname = "shockbolt";
    gi.linkentity(bolt);

    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_HYPERBLASTER);
    gi.multicast(ent->s.origin, MULTICAST_PVS);
    PlayerNoise(ent, start, PNOISE_WEAPON);

    // muzzle against a wall or the floor (the blast jump): burst where the muzzle is
    tr = gi.trace(ent->s.origin, NULL, NULL, bolt->s.origin, bolt, MASK_SHOT);
    if (tr.fraction < 1.0f) {
        VectorMA(bolt->s.origin, -10, forward, bolt->s.origin);
        ARS_ShockBurst(bolt, tr.ent, &tr.plane);
        G_FreeEdict(bolt);
    }
}

static ars_blaster_t *ARS_Bl(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_bl[c] : NULL;
}

static bool ARS_HoldsBlaster(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Blaster") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// Before Weapon_Generic, each weapon think.  The blaster holds a burst of ARS_BOLTS bolts.  Each press fires one
// with no wait in between, so the gaps between them are the player's; a held button fires them one
// think apart.  After the last -- or ARS_TAP_PAUSE after an unfinished burst -- the burst is back.
void ARS_BlasterThink(edict_t *ent)
{
    ars_blaster_t *b = ARS_Bl(ent);
    gclient_t *cl = ent->client;
    bool want;

    if (!ARS_GunOn("blaster") || !b || cl->newweapon)
        return;
    if (b->shots && level.framenum - b->last >= (int)(ARS_TAP_PAUSE * BASE_FRAMERATE))
        b->shots = 0;
    want = (cl->latched_buttons & BUTTON_ATTACK) || ((cl->buttons & BUTTON_ATTACK) && level.framenum > b->last);
    if (b->shots >= ARS_BOLTS) {    // the pause: the gun waits however the button is used
        cl->buttons &= ~BUTTON_ATTACK;
        cl->latched_buttons &= ~BUTTON_ATTACK;
    } else if (want && cl->weaponstate == WEAPON_FIRING && cl->ps.gunframe > 5) {
        cl->latched_buttons &= ~BUTTON_ATTACK;
        cl->ps.gunframe = 5;    // back to the fire frame: Weapon_Generic fires the next bolt now
    }
}

void ARS_BlasterShot(edict_t *ent)
{
    ars_blaster_t *b = ARS_Bl(ent);

    if (!ARS_GunOn("blaster") || !b)
        return;
    b->shots++;
    b->last = level.framenum;
}

// Once a server frame for each person: the alt-fire button.
void ARS_BlasterFrame(edict_t *ent)
{
    ars_blaster_t *b = ARS_Bl(ent);
    gclient_t *cl;
    bool down, tapped;
    float charge;

    if (!b)
        return;
    cl = ent->client;
    down = (cl->buttons & BUTTON_USE) != 0;
    tapped = (cl->latched_buttons & BUTTON_USE) != 0;   // pressed and let go between two frames
    cl->latched_buttons &= ~BUTTON_USE;

    if (!ARS_GunOn("blaster") || level.intermission_framenum || !ARS_HoldsBlaster(ent)) {
        b->charging = false;
        return;
    }
    if (!b->charging) {
        if ((!down && !tapped) || level.framenum < b->next)
            return;
        b->charging = true;
        b->start = level.framenum;
        gi.sound(ent, CHAN_WEAPON, gi.soundindex("weapons/hyprbu1a.wav"), 1, ATTN_NORM, 0);
        if (down)
            return;
    }
    if (down)
        return;     // still charging
    charge = (level.framenum - b->start) * FRAMETIME / ARS_CHARGE_TIME;
    charge = charge < ARS_CHARGE_MIN ? ARS_CHARGE_MIN : charge > 1 ? 1 : charge;
    b->charging = false;
    b->next = level.framenum + (int)(ARS_SHOCK_DELAY * BASE_FRAMERATE);
    ARS_FireShock(ent, charge);
}

// The shared gauge: the charge.
int ARS_BlasterGauge(edict_t *ent, const char **label)
{
    ars_blaster_t *b = ARS_Bl(ent);
    float charge;

    if (!b || !b->charging)
        return -1;
    charge = (level.framenum - b->start) * FRAMETIME / ARS_CHARGE_TIME;
    *label = "CHARGE";
    return charge >= 1 ? 10 : (int)(charge * 10);
}

void ARS_BlasterClear(edict_t *ent)
{
    ars_blaster_t *b = ARS_Bl(ent);

    if (b)
        memset(b, 0, sizeof(*b));
}
