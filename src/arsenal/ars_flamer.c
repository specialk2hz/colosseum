/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_flamer.c -- key 2: the flamethrower (first version, 2026-12-13).  The Super Shotgun
// stands in as the inventory item only; under `arsenal 1` it never fires for a person (bots keep the
// stock gun).  With "flamethrower" in `arsenal_off` the Super Shotgun is the fork's, untouched.
//
// Primary, held: a stream of flame, short range.  What hurts is not the puffs: every server frame the
// flame reaches along the aim at once, out to FLAMER_RANGE, and the first player in it is hurt and set
// on fire (the shared fire, ars_status.c), so it hits where the player looks with no leading of a
// moving target.  The puffs are the picture of it, fast enough to keep up, and they light fuel.
// It runs on cells, with a rocket every few puffs.
// Alt-fire (the +use button), Douse: sprays unlit fuel.  On a player it soaks them for a while; on a
// floor, wall or ceiling it stays as a puddle.  Any fire, anyone's, lights fuel: a soaked player burns far longer, a
// puddle becomes a flame patch that burns whoever stands in it and lights the puddles next to it.
// Water washes fuel off a player and puts their fire out.
//
// Every number is a draft for play testing.

#include "../g_local.h"
#include "arsenal.h"

#define FLAMER_RANGE        380.0f  // how far the flame reaches and hurts
#define FLAMER_SPEED        950     // a puff's speed: the stream is out there almost at once
#define FLAMER_LIFE         4       // server frames a puff flies: FLAMER_RANGE at that speed
#define FLAMER_DAMAGE       6       // each server frame the flame is on somebody: 60 a second
#define FLAMER_WIDTH        10.0f   // half the thickness of what hurts
#define FLAMER_LEAD         0.1f    // seconds the stream is drawn ahead along the player's velocity, plus their ping
#define FLAMER_ROCKET       10      // puffs a rocket lasts
#define FLAMER_LIGHT_R      44.0f   // a puff lights fuel this near its path
#define FUEL_SPEED          520
#define FUEL_REFIRE         2       // server frames between blobs
#define FUEL_PUDDLE_TIME    30.0f   // seconds a puddle lies unlit
#define FUEL_PATCH_TIME     6.0f    // seconds a lit puddle burns
#define FUEL_PATCH_R        52.0f   // it burns players this near
#define FUEL_CHAIN_R        80.0f   // and lights fuel this near
#define FUEL_MERGE_R        36.0f   // a blob landing this near an unlit puddle renews it
#define FUEL_MAX            40      // puddles a player can have out (10 at first: a slick ended after 360 units)
#define FUEL_MAX_ALL        100     // and all players together: every puddle is an entity, and a map has 1024
#define FLAMER_SOUND        "arsenal/flame_loop.wav"    // our own, in the client pack (silent without it)
#define FUEL_SOUND          "world/steam1.wav"
#define PATCH_SOUND         "arsfire/burn.wav"          // the private pack's burning loop, as on a flare
#define FLAMER_SPRITE       "sprites/arspuff.sp2"       // our own ball of fire (mkfire.py), 6 frames: one a server frame as a puff ages
#define FLAMER_FRAMES       6
#define FUEL_JET_SEGS       6       // beams the stream is made of
#define FUEL_SLICK          "models/objects/arsslick/tris%d.md2"    // an unlit puddle: a flat film with petrol's rainbow
                                                                    // sheen (tools/arsenal/mkslick.py, client pack)
#define FUEL_SLICKS         4       // different films: a small one for tight places, then three sizes, so puddles do not all match
#define FUEL_SLICK_SKINS    6       // the same film with its colour bands moved on: stepped, it shimmers
#define FUEL_SLICK_STEP     3       // server frames a skin shows
#define FUEL_JET_COLOUR     0x3b3b3b3b  // amber brown in Quake 2's palette
#define FUEL_JET_STEPS      12      // steps of flight the stream is drawn over
#define FUEL_JET_DT         0.05f   // seconds of flight between two of them

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_FlamerThink
    int     puffs;      // since the last rocket was paid
    int     fuel_next;
    int     dry_next;   // no "empty" click before this framenum
    bool    sounding;
    edict_t *jet[FUEL_JET_SEGS];    // the stream, seen
} ars_flamer_t;

static ars_flamer_t ars_fm[MAX_CLIENTS];

void ars_puff_think(edict_t *self);
void ars_puff_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
void ars_fuel_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
void ars_puddle_think(edict_t *self);

static ars_flamer_t *ARS_Fm(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_fm[c] : NULL;
}

static bool ARS_FlamerOwns(edict_t *ent)
{
    return ARS_GunOn("flamethrower") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_FlamerInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_FlamerOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Super Shotgun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_SuperShotgun, before it looks at the fire button: the press is kept for the
// flamethrower and taken from the stand-in, which therefore never fires.
void ARS_FlamerThink(edict_t *ent)
{
    ars_flamer_t *f = ARS_Fm(ent);
    gclient_t *cl = ent->client;

    if (!f || !ARS_FlamerOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        f->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_IsPuddle(edict_t *e)
{
    return e->inuse && e->classname && !strcmp(e->classname, "ars_puddle");
}

static void ARS_FuelSplash(vec3_t pos, vec3_t dir, int count)
{
    vec3_t up = { 0, 0, 1 };

    if (!dir)
        dir = up;
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPLASH);    // read by the client as count, position, direction, splash colour
    gi.WriteByte(count);
    gi.WritePosition(pos);
    gi.WriteDir(dir);
    gi.WriteByte(SPLASH_BROWN_WATER);
    gi.multicast(pos, MULTICAST_PVS);
}

static void ARS_PuddleLight(edict_t *p)
{
    if (p->style)
        return;
    p->style = 1;   // lit
    p->count = level.framenum + (int)(FUEL_PATCH_TIME * BASE_FRAMERATE);
    p->s.sound = gi.soundindex(PATCH_SOUND);
    gi.sound(p, CHAN_VOICE, gi.soundindex("weapons/rocklf1a.wav"), 0.7f, ATTN_NORM, 0);   // a whoosh as it catches
                                                                                            // (a burning player's cry was wrong here)
}

// Any fire, anyone's, lights fuel: called for every flame of the mod (a flamethrower puff, a burning
// player, a flare, a flame patch) with where it is.  Unlit puddles near it catch, and soaked players
// near it are set on fire, which their fuel then feeds (ARS_Afflict).
void ARS_FuelIgnite(vec3_t pos, float radius, edict_t *by)
{
    edict_t *e;
    vec3_t d;
    int i;

    if (!ARS_Enabled())
        return;
    for (i = 1, e = g_edicts + 1; i < globals.num_edicts; i++, e++) {
        if (!e->inuse)
            continue;
        if (i <= game.maxclients) {
            if (e->health < 1 || e->deadflag || !ARS_StatusOn(e, ARS_FUEL))
                continue;
            VectorSubtract(e->s.origin, pos, d);
            if (VectorLength(d) <= radius + 24)
                ARS_Afflict(e, by, ARS_FIRE);
        } else if (ARS_IsPuddle(e) && !e->style) {
            VectorSubtract(e->s.origin, pos, d);
            if (VectorLength(d) <= radius + 24)
                ARS_PuddleLight(e);
        }
    }
}

// A puddle: a rainbow film on the surface while unlit, a flame once lit.  Whoever
// poured it has the credit for what it burns.
void ars_puddle_think(edict_t *self)
{
    edict_t *e, *by = self->activator;
    vec3_t d, foot;
    int i;

    self->nextthink = level.framenum + 1;
    if (level.framenum >= self->count) {
        G_FreeEdict(self);
        return;
    }
    if (!self->style) {     // unlit: the film shimmers (it was a brown splash now and then, no model)
        self->s.skinnum = ((level.framenum + (self - g_edicts) * 2) / FUEL_SLICK_STEP) % FUEL_SLICK_SKINS;
        return;
    }
    VectorClear(self->s.angles);
    self->s.skinnum = 0;
    if (!by || !by->inuse || !by->client)
        by = self;
    VectorCopy(self->s.origin, foot);
    foot[0] += crandom() * 4;
    foot[1] += crandom() * 4;
    ARS_Flame(self, foot, false);
    VectorCopy(self->pos1, self->s.origin);     // the flame wavers about the puddle, which stays put
    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (!e->inuse || e->health < 1 || e->deadflag || !e->takedamage)
            continue;
        VectorSubtract(e->s.origin, self->s.origin, d);
        if (VectorLength(d) <= FUEL_PATCH_R && CanDamage(e, self))
            ARS_Afflict(e, by, ARS_FIRE);
    }
    ARS_FuelIgnite(self->s.origin, FUEL_CHAIN_R, by);
}

static void ARS_PuddleLimit(edict_t *ent)
{
    edict_t *e, *oldest;
    int i, n;

    for (;;) {
        n = 0;
        oldest = NULL;
        for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
            if (ARS_IsPuddle(e) && e->activator == ent && !e->style) {
                n++;
                if (!oldest || e->count < oldest->count)
                    oldest = e;
            }
        if (n < FUEL_MAX || !oldest)
            break;
        G_FreeEdict(oldest);
    }
    for (;;) {      // and everybody's together: the oldest unlit one of anyone goes
        n = 0;
        oldest = NULL;
        for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
            if (ARS_IsPuddle(e)) {
                n++;
                if (!e->style && (!oldest || e->count < oldest->count))
                    oldest = e;
            }
        if (n < FUEL_MAX_ALL || !oldest)
            return;
        G_FreeEdict(oldest);
    }
}

// Does a film of this reach lie wholly on the surface at `pos`?  Eight points around it, each
// looked for just under the film: over an edge there is nothing, and past the foot of a stair's
// front face the point is inside the next step.
static bool ARS_SlickFits(vec3_t pos, vec3_t n, float reach)
{
    vec3_t up, t1, t2, a, b;
    trace_t tr;
    int k;

    VectorSet(up, 0, 0, 1);
    if (fabsf(n[2]) > 0.9f)
        VectorSet(up, 1, 0, 0);
    CrossProduct(n, up, t1);
    VectorNormalize(t1);
    CrossProduct(n, t1, t2);
    for (k = 0; k < 8; k++) {
        float c = cosf(k * M_PI / 4) * reach, sn = sinf(k * M_PI / 4) * reach;

        VectorMA(pos, c, t1, a);
        VectorMA(a, sn, t2, a);
        VectorMA(a, -6, n, b);
        VectorMA(a, 2, n, a);
        tr = gi.trace(a, NULL, NULL, b, NULL, MASK_SOLID);
        if (tr.startsolid || tr.allsolid || tr.fraction >= 1)
            return false;
    }
    return true;
}

static void ARS_PuddleSpawn(edict_t *by, vec3_t at, vec3_t normal)
{
    // how far each film reaches, by its number (tools/arsenal/mkslick.py SIZES; the film fades out
    // well inside its model)
    static const float fit[FUEL_SLICKS] = { 11, 22, 26, 31 };
    edict_t *e, *p;
    vec3_t d, pos, n, down;
    trace_t tr;
    int i, pick, fits[FUEL_SLICKS], nfit = 0;

    VectorCopy(at, pos);
    VectorSet(n, 0, 0, 1);
    if (normal && VectorLength(normal) > 0.5f)
        VectorCopy(normal, n);
    // Fuel on an upright face too small to hold it -- the front of a stair, the side of a ledge --
    // runs down to the floor under it.  (Drawn there, the film stood up in the air past the step.)
    if (fabsf(n[2]) < 0.7f && !ARS_SlickFits(pos, n, fit[0])) {
        VectorMA(pos, 4, n, d);
        VectorCopy(d, down);
        down[2] -= 256;
        tr = gi.trace(d, NULL, NULL, down, NULL, MASK_SOLID);
        if (tr.fraction < 1 && !tr.startsolid && tr.plane.normal[2] > 0.7f) {
            VectorCopy(tr.endpos, pos);
            VectorCopy(tr.plane.normal, n);
        }
    }
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++) {
        if (!ARS_IsPuddle(e))
            continue;
        VectorSubtract(e->pos1, pos, d);
        if (VectorLength(d) > FUEL_MERGE_R)
            continue;
        if (!e->style)      // more fuel on an unlit puddle: it lasts from now; on a burning one it is gone
            e->count = level.framenum + (int)(FUEL_PUDDLE_TIME * BASE_FRAMERATE);
        return;
    }
    ARS_PuddleLimit(by);
    p = G_Spawn();
    p->classname = "ars_puddle";
    p->activator = by;
    p->movetype = MOVETYPE_NONE;
    p->solid = SOLID_NOT;
    VectorCopy(n, p->movedir);
    // the biggest films that lie wholly on the surface here, one of them at random; on a stair's
    // tread or a narrow ledge that is the small one, and it is the small one where nothing fits
    for (i = 1; i < FUEL_SLICKS; i++)
        if (ARS_SlickFits(pos, n, fit[i]))
            fits[nfit++] = i;
    pick = nfit ? fits[(int)(random() * nfit) % nfit] : 0;
    VectorMA(pos, 3, p->movedir, p->s.origin);  // just off the surface it lies or hangs on: an entity
                                                // inside a wall reaches nobody
    VectorCopy(p->s.origin, p->pos1);
    p->count = level.framenum + (int)(FUEL_PUDDLE_TIME * BASE_FRAMERATE);
    // the film lies on the surface: the model's flat side is across its X axis, which the angles
    // point along the surface's normal; turned at random about it so no two puddles match.  Not
    // full bright: it takes the light of where it lies, and so sits in the floor instead of on it.
    p->s.modelindex = gi.modelindex(va(FUEL_SLICK, pick));
    vectoangles(p->movedir, p->s.angles);
    p->s.angles[ROLL] = random() * 360;
    p->s.renderfx = RF_TRANSLUCENT;
    p->think = ars_puddle_think;
    p->nextthink = level.framenum + 1;
    gi.linkentity(p);
}

// A blob of fuel in flight.
void ars_fuel_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    edict_t *by = self->activator;

    if (other == self->owner)
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        G_FreeEdict(self);
        return;
    }
    ARS_FuelSplash(self->s.origin, plane ? plane->normal : NULL, 10);
    if (other->client && other->takedamage && other->health > 0)
        ARS_Afflict(other, by, ARS_FUEL);
    else if (!(gi.pointcontents(self->s.origin) & MASK_WATER))
        ARS_PuddleSpawn(by, self->s.origin, plane ? plane->normal : NULL);     // floor, wall or ceiling
    G_FreeEdict(self);
}

// The jet, seen: one unbroken stream bending to the floor along the arc the fuel flies -- a chain of
// short amber beams laid end to end, thick at the nozzle and thinner as it falls, moved every server
// frame to where the player aims now (the client slides a beam's ends between frames), with a splash
// only where it lands.  (A tossed bubble sprite, then puffs of brown particles all along the arc, were
// tried first: neither looked like liquid.)
static bool ARS_JetIsSeg(edict_t *ent, edict_t *b)
{
    return b && b->inuse && b->owner == ent && b->classname && !strcmp(b->classname, "ars_jet");
}

static void ARS_JetHide(edict_t *ent, ars_flamer_t *f)
{
    int i;

    for (i = 0; i < FUEL_JET_SEGS; i++)
        if (ARS_JetIsSeg(ent, f->jet[i]) && !(f->jet[i]->svflags & SVF_NOCLIENT)) {
            f->jet[i]->svflags |= SVF_NOCLIENT;
            gi.linkentity(f->jet[i]);
        }
}

static void ARS_FuelJet(edict_t *ent, ars_flamer_t *f, vec3_t start, vec3_t dir)
{
    static const int width[FUEL_JET_SEGS] = { 5, 5, 4, 4, 3, 3 };
    vec3_t vel, pos, last;
    edict_t *b;
    trace_t tr;
    float t;
    bool landed = false;
    int i;

    VectorScale(dir, FUEL_SPEED, vel);
    vel[2] += 90;
    VectorCopy(start, last);
    for (i = 0; i < FUEL_JET_SEGS; i++) {
        b = f->jet[i];
        if (!ARS_JetIsSeg(ent, b)) {    // a map change or a reused slot leaves a stale pointer
            b = f->jet[i] = G_Spawn();
            b->classname = "ars_jet";
            b->owner = ent;
            b->movetype = MOVETYPE_NONE;
            b->solid = SOLID_NOT;
            b->s.modelindex = 1;        // a beam needs any model to be sent
            b->s.renderfx = RF_BEAM | RF_TRANSLUCENT;
            b->s.skinnum = FUEL_JET_COLOUR;
            b->s.frame = width[i];
            VectorSet(b->mins, -8, -8, -8);
            VectorSet(b->maxs, 8, 8, 8);
        }
        if (landed) {
            if (!(b->svflags & SVF_NOCLIENT)) {
                b->svflags |= SVF_NOCLIENT;
                gi.linkentity(b);
            }
            continue;
        }
        t = (i + 1) * FUEL_JET_DT * (FUEL_JET_STEPS / FUEL_JET_SEGS);
        VectorMA(start, t, vel, pos);
        pos[2] -= 0.5f * sv_gravity->value * t * t;
        tr = gi.trace(last, NULL, NULL, pos, ent, MASK_SHOT);
        VectorCopy(last, b->s.origin);
        VectorCopy(tr.endpos, b->s.old_origin);
        b->svflags &= ~SVF_NOCLIENT;
        gi.linkentity(b);
        if (tr.fraction < 1) {
            ARS_FuelSplash(tr.endpos, tr.plane.normal, 10);     // it lands here
            landed = true;
        }
        VectorCopy(pos, last);
    }
}

static void ARS_FuelFire(edict_t *ent, vec3_t start, vec3_t dir)
{
    edict_t *b = G_Spawn();

    b->classname = "ars_fuel";
    b->owner = ent;
    b->activator = ent;
    b->movetype = MOVETYPE_TOSS;
    b->solid = SOLID_BBOX;
    b->clipmask = MASK_SHOT;
    b->svflags = SVF_PROJECTILE;
    VectorClear(b->mins);
    VectorClear(b->maxs);
    VectorCopy(start, b->s.origin);
    VectorCopy(start, b->s.old_origin);
    VectorScale(dir, FUEL_SPEED, b->velocity);
    b->velocity[0] += crandom() * 40;
    b->velocity[1] += crandom() * 40;
    b->velocity[2] += 90 + crandom() * 30;
    b->touch = ars_fuel_touch;     // no model: the jet is drawn by ARS_FuelJet, the blob only carries the fuel
    b->think = G_FreeEdict;
    b->nextthink = level.framenum + 30;
    gi.linkentity(b);
}

// A puff of flame in flight is a ball cut from the same filmed fire as the standing flames, growing
// and cooling as it ages (an upright flame model, Quake 2's fireball with its white and blue, and a
// drawn ball of fire were tried first).
static void ARS_PuffLook(edict_t *p)
{
    int age = (FLAMER_LIFE - (p->count - level.framenum)) * FLAMER_FRAMES / FLAMER_LIFE;

    p->s.modelindex = gi.modelindex(FLAMER_SPRITE);
    p->s.renderfx = 0;
    p->s.frame = age < 0 ? 0 : age >= FLAMER_FRAMES ? FLAMER_FRAMES - 1 : age;
    p->s.effects = (p->style & 1) ? 0 : ARS_FireGlow();    // every other puff carries the light
    gi.linkentity(p);
}

// A puff of flame in flight.
void ars_puff_think(edict_t *self)
{
    edict_t *by = self->activator;

    self->nextthink = level.framenum + 1;
    if (level.framenum >= self->count || !by || !by->inuse || (gi.pointcontents(self->s.origin) & MASK_WATER)) {
        G_FreeEdict(self);
        return;
    }
    ARS_PuffLook(self);
    ARS_FuelIgnite(self->s.origin, FLAMER_LIGHT_R, by);
}

void ars_puff_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    edict_t *by = self->activator;

    if (other == self->owner)
        return;
    if (by && by->inuse)
        ARS_FuelIgnite(self->s.origin, FLAMER_LIGHT_R, by);     // the hurting is ARS_FlamerBurn's
    G_FreeEdict(self);
}

static void ARS_PuffFire(edict_t *ent, vec3_t start, vec3_t dir, int n)
{
    edict_t *p = G_Spawn();

    p->classname = "ars_puff";
    p->owner = ent;
    p->activator = ent;
    p->style = n;
    p->count = level.framenum + FLAMER_LIFE;
    p->movetype = MOVETYPE_FLYMISSILE;
    p->solid = SOLID_BBOX;
    p->clipmask = MASK_SHOT;
    p->svflags = SVF_PROJECTILE;
    VectorSet(p->mins, -4, -4, -4);     // a little body, so a stream is not a needle
    VectorSet(p->maxs, 4, 4, 4);
    VectorCopy(start, p->s.origin);
    VectorCopy(start, p->s.old_origin);
    VectorScale(dir, FLAMER_SPEED, p->velocity);
    p->velocity[0] += crandom() * 25;
    p->velocity[1] += crandom() * 25;
    p->velocity[2] += crandom() * 25;
    p->touch = ars_puff_touch;
    p->think = ars_puff_think;
    p->nextthink = level.framenum + 1;
    ARS_PuffLook(p);
}

// The flame itself, this server frame: along the aim from the eye, the first thing within reach.
static void ARS_FlamerBurn(edict_t *ent, vec3_t start, vec3_t forward)
{
    vec3_t end, mins = { -FLAMER_WIDTH, -FLAMER_WIDTH, -FLAMER_WIDTH }, maxs = { FLAMER_WIDTH, FLAMER_WIDTH, FLAMER_WIDTH };
    trace_t tr;

    VectorMA(start, FLAMER_RANGE, forward, end);
    tr = gi.trace(start, mins, maxs, end, ent, MASK_SHOT);
    if (tr.fraction >= 1 || !tr.ent)
        return;
    ARS_FuelIgnite(tr.endpos, FLAMER_LIGHT_R, ent);
    if (!tr.ent->takedamage)
        return;
    T_Damage(tr.ent, ent, ent, forward, tr.endpos, tr.plane.normal, FLAMER_DAMAGE, 0, DAMAGE_ENERGY, MOD_CHAINFIST);
    if (tr.ent->client && tr.ent->health > 0)
        ARS_Afflict(tr.ent, ent, ARS_FIRE);
}

// Take `n` of an ammo.  False = not enough (nothing is taken).
static bool ARS_FlamerPay(edict_t *ent, const char *name, int n)
{
    const gitem_t *it = FindItem(name);
    int idx;

    if (((int)dmflags->value & DF_INFINITE_AMMO) || !it)
        return true;
    idx = ITEM_INDEX(it);
    if (ent->client->pers.inventory[idx] < n)
        return false;
    ent->client->pers.inventory[idx] -= n;
    return true;
}

// Once a server frame for each person.
void ARS_FlamerFrame(edict_t *ent)
{
    ars_flamer_t *f = ARS_Fm(ent);
    gclient_t *cl;
    vec3_t forward, right, up, start, eye, shown;
    bool attack, use, fired = false, sprayed = false;

    if (!f)
        return;
    cl = ent->client;
    attack = f->attack;
    f->attack = false;
    if (level.intermission_framenum || !ARS_FlamerInHand(ent)) {
        if (f->sounding) {
            cl->weapon_sound = 0;
            f->sounding = false;
        }
        ARS_JetHide(ent, f);
        return;
    }
    use = (cl->buttons & BUTTON_USE) != 0;
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;
    VectorCopy(eye, start);
    start[2] -= 8;
    VectorMA(start, 18, forward, start);
    VectorMA(start, 6, right, start);
    // Where the stream is drawn from.  The server knows the player a moment in the past (their client
    // predicts their movement), so a strafing player would see the stream leave from behind them: it
    // starts where they will be by the time it is drawn, as the saber's blade does.
    VectorMA(start, (cl->ps.pmove.pm_flags & PMF_NO_PREDICTION) ? 0 : FLAMER_LEAD + cl->ping * 0.001f, ent->velocity, shown);     // no lead in a slide
    if (gi.trace(start, NULL, NULL, shown, ent, MASK_SOLID).fraction < 1)
        VectorCopy(start, shown);

    if (attack && ent->waterlevel < 3) {
        if (ARS_FlamerPay(ent, "Cells", 1) && (f->puffs + 1 < FLAMER_ROCKET || ARS_FlamerPay(ent, "Rockets", 1))) {
            if (++f->puffs >= FLAMER_ROCKET)
                f->puffs = 0;
            ARS_PuffFire(ent, shown, forward, f->puffs);
            ARS_FlamerBurn(ent, eye, forward);
            PlayerNoise(ent, start, PNOISE_WEAPON);
            fired = true;
        }
    } else if (use && !attack && level.framenum >= f->fuel_next) {
        f->fuel_next = level.framenum + FUEL_REFIRE;
        if (ARS_FlamerPay(ent, "Cells", 1)) {
            ARS_FuelFire(ent, start, forward);
            sprayed = true;
        }
    } else if (use && !attack)
        sprayed = true;     // between two blobs: the hiss goes on
    if (sprayed)
        ARS_FuelJet(ent, f, shown, forward);
    else
        ARS_JetHide(ent, f);

    if ((attack || use) && !fired && !sprayed && level.framenum >= f->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        f->dry_next = level.framenum + 10;
    }
    cl->weapon_sound = fired ? gi.soundindex(FLAMER_SOUND) : sprayed ? gi.soundindex(FUEL_SOUND) : 0;
    f->sounding = fired || sprayed;
}

// A cell for a puff (ars_select.c: a gun with no ammo cannot be chosen).
bool ARS_FlamerAmmo(edict_t *ent)
{
    const gitem_t *cells = FindItem("Cells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !cells || ent->client->pers.inventory[ITEM_INDEX(cells)] >= 1;
}

void ARS_FlamerPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("flamethrower")) {
        gi.modelindex(FLAMER_SPRITE);
        for (int i = 0; i < FUEL_SLICKS; i++)
            gi.modelindex(va(FUEL_SLICK, i));
    }
}

// A slot's next player starts clean; the last one's unlit puddles go with them.
void ARS_FlamerClear(edict_t *ent)
{
    ars_flamer_t *f = ARS_Fm(ent);
    edict_t *e;
    int i;

    if (!f)
        return;
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
        if (ARS_IsPuddle(e) && e->activator == ent && !e->style)
            G_FreeEdict(e);
    for (i = 0; i < FUEL_JET_SEGS; i++)
        if (ARS_JetIsSeg(ent, f->jet[i]))
            G_FreeEdict(f->jet[i]);
    memset(f, 0, sizeof(*f));
}
