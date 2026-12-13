/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_flare.c -- key 1: the Riveter, first called the flare gun (prototype, 2026-12-12;
// renamed 2026-12-13, the code keeps "flare" for the gun and its spikes).  The Phalanx stands in as
// the inventory item only; under `arsenal 1` it never fires.
// Off for a server with "riveter" in `arsenal_off`.
//
// Primary: a flare, for a few shells: a red-hot spike that drives into what it hits and burns at its head:
//   on a floor, wall or ceiling it is a trap -- whoever comes close is set on fire, its owner too;
//   on a player it rides along, hurts a little on the hit and keeps them burning while it lasts,
//   which is much shorter than a planted one.  Water puts a flare on a player out.
//   A few may be out at once; one more removes the oldest.
// Alt-fire (+use): every flare the player has out goes off.  One on a player is the pay-off: land a
//   flare or two, then burst them.  Planted ones burst as traps.
// The burning is ars_status.c's shared fire.  It runs once a server frame for a person (bots keep
// the stock Phalanx).
//
// Every number below is a draft to change after play.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define FLARE_SHELLS        5       // shells a flare costs
#define FLARE_SPEED         1100.0f
#define FLARE_REFIRE        7       // server frames between flares
#define FLARE_MAX           3       // out at once, planted and on players together
#define FLARE_LIFE          20.0f   // seconds a planted flare burns
#define FLARE_COOL          5       // skins of the spike model, red hot to cold iron (mkspike.py COOL)
#define FLARE_STUCK_LIFE    5.0f    // seconds one burns on a player
#define FLARE_FLY_LIFE      3.0f    // seconds one may fly
#define FLARE_HIT           15      // damage of a direct hit
#define FLARE_TOUCH_R       40.0f   // how near a planted flare sets a player on fire
#define FLARE_BURST_STUCK   35      // the burst of a flare on a player
#define FLARE_BURST         60      // the burst of a planted flare, at its centre
#define FLARE_BURST_R       150.0f
#define FLARE_BURST_DELAY   10      // server frames between bursts
#define FLARE_LEN           12.0f   // from the entity's origin back to the spike's head: mkspike.py's LEN - SUNK
#define FLARE_SOUND_FIRE    "arsenal/flare_fire.wav"    // our own, in the client pack (silent without it)
#define FLARE_SOUND_BURN    "arsfire/burn.wav"          // a burning loop from the private client pack (silent without it)
#define FLARE_MODEL         "models/objects/arspike/tris.md2"

typedef struct {
    int     next;           // framenum the next flare may be fired
    int     burst_next;
    bool    attack;         // fire was wanted since the last frame
    bool    use_down;
} ars_flare_t;

static ars_flare_t ars_flare[MAX_CLIENTS];

static ars_flare_t *ARS_Flare(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_flare[c] : NULL;
}

static bool ARS_FlareOwns(edict_t *ent)
{
    return ARS_GunOn("riveter") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_FlareInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_FlareOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Phalanx") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// Each weapon think of the stand-in, before it looks at the fire button: the press is kept for the
// flare gun and taken from the Phalanx, which therefore never fires.
void ARS_FlareThink(edict_t *ent)
{
    ars_flare_t *f = ARS_Flare(ent);
    gclient_t *cl = ent->client;

    if (!f || !ARS_FlareOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        f->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_IsFlare(edict_t *e)
{
    return e->inuse && e->classname && !strcmp(e->classname, "ars_flare");
}

// A flare is a red-hot railroad spike, a model of our own made by tools/arsenal/mkspike.py: its
// point is the entity's origin and it faces the way it flew, so it looks driven in.  A client needs
// the model in a pack (a stock grenade and a beam were tried: a grenade, and a long stick).  Once
// it has stuck, a flame burns at its tip: a second entity, kept in self->target_ent.
static void ARS_FlareFree(edict_t *self)
{
    edict_t *fl = self->target_ent;

    if (fl && fl->inuse && fl->classname && !strcmp(fl->classname, "ars_flareflame"))
        G_FreeEdict(fl);
    G_FreeEdict(self);
}

static void ARS_FlareLight(edict_t *self, vec3_t at)
{
    edict_t *fl = self->target_ent;
    vec3_t foot;

    if (!fl || !fl->inuse || !fl->classname || strcmp(fl->classname, "ars_flareflame")) {
        fl = self->target_ent = G_Spawn();
        fl->classname = "ars_flareflame";
        fl->movetype = MOVETYPE_NONE;
        fl->solid = SOLID_NOT;
    }
    self->s.effects = 0;                // the spike's own steady light was for its flight
    VectorCopy(at, foot);
    foot[0] += crandom() * 3;           // the flame wavers, and its light with it
    foot[1] += crandom() * 3;
    foot[2] += crandom() * 2;
    ARS_Flame(fl, foot, true);
    fl->s.sound = gi.soundindex(FLARE_SOUND_BURN);  // the fire is heard: a loop on the flame, louder up close
}

static void ARS_FlarePuff(edict_t *self)
{
    vec3_t up = { 0, 0, 1 };

    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_WELDING_SPARKS);    // read by the client as count, position, direction, palette colour
    gi.WriteByte(12);
    gi.WritePosition(self->s.origin);
    gi.WriteDir(up);
    gi.WriteByte(0xe0);
    gi.multicast(self->s.origin, MULTICAST_PVS);
}

// A flare each server frame: in flight, planted, or on a player (self->enemy).
// self->owner is cleared when it sticks, so its owner can be burned and can touch it; the one who
// fired it is kept in self->activator.
void ars_flare_think(edict_t *self)
{
    edict_t *e, *by = self->activator;
    vec3_t d, head;
    int i;

    self->nextthink = level.framenum + 1;
    if (level.framenum >= self->count || !by || !by->inuse || !by->client) {
        ARS_FlarePuff(self);    // burned out, or nobody's any more
        ARS_FlareFree(self);
        return;
    }
    if (self->movetype == MOVETYPE_FLYMISSILE)
        return;     // still flying, point first
    if ((e = self->enemy) != NULL) {    // riding a player, stuck in their chest
        if (!e->inuse || e->health < 1 || e->deadflag || e->waterlevel >= 2) {
            ARS_FlareFree(self);
            return;
        }
        VectorCopy(e->s.origin, self->s.origin);    // its point in their chest, the rest out the way it came
        self->s.origin[2] += 12;
        gi.linkentity(self);
        VectorMA(self->s.origin, -FLARE_LEN, self->movedir, d);
        ARS_FlareLight(self, d);
        ARS_Afflict(e, by, ARS_FIRE);
        ARS_FuelIgnite(d, 30, by);
        return;
    }
    VectorMA(self->s.origin, -FLARE_LEN, self->movedir, head);  // planted: the flame at its head
    // it cools as it burns down: the skin shows how long the trap has left, cold iron at the very end
    self->s.skinnum = (int)((1.0f - (self->count - level.framenum) / (FLARE_LIFE * BASE_FRAMERATE)) * FLARE_COOL);
    self->s.skinnum = self->s.skinnum < 0 ? 0 : self->s.skinnum >= FLARE_COOL ? FLARE_COOL - 1 : self->s.skinnum;
    ARS_FlareLight(self, head);
    ARS_FuelIgnite(head, 30, by);   // a flare is a fire: fuel near it lights
    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {     // planted: a trap
        if (!e->inuse || e->health < 1 || e->deadflag || !e->takedamage)
            continue;
        VectorSubtract(e->s.origin, head, d);
        if (VectorLength(d) > FLARE_TOUCH_R + 24)
            continue;
        // The spike's point is sunk in the wall, where nothing can be seen from: the check is made
        // from its head, out in the open.
        VectorCopy(self->s.origin, d);
        VectorCopy(head, self->s.origin);
        if (CanDamage(e, self))
            ARS_Afflict(e, by, ARS_FIRE);
        VectorCopy(d, self->s.origin);
    }
}

void ars_flare_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    edict_t *by = self->activator;

    if (other == self->owner || (other->classname && !strcmp(other->classname, "ars_flare")))
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        ARS_FlareFree(self);
        return;
    }
    VectorClear(self->velocity);
    self->movetype = MOVETYPE_NONE;
    self->solid = SOLID_NOT;
    self->owner = NULL;
    self->touch = NULL;
    if (other->client && other->takedamage) {   // a direct hit: it rides them
        self->enemy = other;
        self->count = level.framenum + (int)(FLARE_STUCK_LIFE * BASE_FRAMERATE);
        T_Damage(other, self, by, self->movedir, self->s.origin, plane ? plane->normal : vec3_origin, FLARE_HIT, 10,
                 0, MOD_CHAINFIST);
        if (other->health > 0)
            ARS_Afflict(other, by, ARS_FIRE);
        gi.sound(other, CHAN_BODY, gi.soundindex("player/burn1.wav"), 1, ATTN_NORM, 0);
    } else {                                    // planted
        if (plane && VectorLength(plane->normal) > 0.5f)
            VectorNegate(plane->normal, self->movedir); // driven straight into the surface it hit
        VectorMA(self->s.origin, -1, self->movedir, self->s.origin);    // just outside the surface: an entity
                                                                        // inside a wall is not sent to clients
        vectoangles(self->movedir, self->s.angles);
        self->count = level.framenum + (int)(FLARE_LIFE * BASE_FRAMERATE);
        gi.sound(self, CHAN_VOICE, gi.soundindex("weapons/grenlb1b.wav"), 1, ATTN_NORM, 0);
    }
    gi.linkentity(self);
}

// With the limit reached, the oldest of the player's flares goes.
static void ARS_FlareLimit(edict_t *ent)
{
    edict_t *e, *oldest;
    int i, n;

    for (;;) {
        n = 0;
        oldest = NULL;
        for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
            if (ARS_IsFlare(e) && e->activator == ent) {
                n++;
                if (!oldest || e->style < oldest->style)
                    oldest = e;
            }
        if (n < FLARE_MAX || !oldest)
            return;
        ARS_FlarePuff(oldest);
        ARS_FlareFree(oldest);
    }
}

static void ARS_FlareFire(edict_t *ent, vec3_t start, vec3_t dir)
{
    edict_t *fl;

    ARS_FlareLimit(ent);
    fl = G_Spawn();
    fl->classname = "ars_flare";
    fl->owner = ent;
    fl->activator = ent;
    fl->style = level.framenum;     // when it was fired: the oldest goes first
    fl->count = level.framenum + (int)(FLARE_FLY_LIFE * BASE_FRAMERATE);    // framenum it dies
    fl->movetype = MOVETYPE_FLYMISSILE;
    fl->solid = SOLID_BBOX;
    fl->clipmask = MASK_SHOT;
    fl->svflags = SVF_PROJECTILE;
    VectorClear(fl->mins);
    VectorClear(fl->maxs);
    VectorCopy(start, fl->s.origin);
    VectorCopy(dir, fl->movedir);
    VectorScale(dir, FLARE_SPEED, fl->velocity);
    fl->s.modelindex = gi.modelindex(FLARE_MODEL);
    fl->s.renderfx = RF_FULLBRIGHT;     // red hot: it does not go dark in a dark room
    vectoangles(dir, fl->s.angles);
    VectorCopy(start, fl->s.old_origin);
    fl->s.effects = EF_HYPERBLASTER;    // its light, in flight and after
    fl->touch = ars_flare_touch;
    fl->think = ars_flare_think;
    fl->nextthink = level.framenum + 1;
    gi.linkentity(fl);
}

// Alt-fire: every flare of the player's goes off.  False = none out.
static bool ARS_FlareBurst(edict_t *ent)
{
    edict_t *e, *o;
    vec3_t d;
    bool any = false;
    int i, j;

    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++) {
        if (!ARS_IsFlare(e) || e->activator != ent || e->movetype == MOVETYPE_FLYMISSILE)
            continue;
        any = true;
        if (e->enemy && e->enemy->inuse)
            VectorCopy(e->enemy->s.origin, e->s.origin);    // at its carrier's centre: they take all of it
        else
            VectorMA(e->s.origin, -FLARE_LEN, e->movedir, e->s.origin);     // a planted one bursts from its head,
                                                                            // out in the open: its point is in the wall
        gi.WriteByte(svc_temp_entity);
        gi.WriteByte(TE_EXPLOSION1);    // read as a position
        gi.WritePosition(e->s.origin);
        gi.multicast(e->s.origin, MULTICAST_PHS);
        T_RadiusDamage(e, ent, e->enemy ? FLARE_BURST_STUCK : FLARE_BURST, NULL, FLARE_BURST_R, MOD_CHAINFIST);
        for (j = 1, o = g_edicts + 1; j <= game.maxclients; j++, o++) {
            if (!o->inuse || o->health < 1 || o->deadflag || !o->takedamage)
                continue;
            VectorSubtract(o->s.origin, e->s.origin, d);
            if (VectorLength(d) <= FLARE_BURST_R && CanDamage(o, e))
                ARS_Afflict(o, ent, ARS_FIRE);
        }
        ARS_FlareFree(e);
    }
    return any;
}

// Once a server frame for each person.
void ARS_FlareFrame(edict_t *ent)
{
    ars_flare_t *f = ARS_Flare(ent);
    gclient_t *cl;
    const gitem_t *shells;
    vec3_t forward, right, up, start;
    bool use, pressed, attack;
    int idx;

    if (!f)
        return;
    cl = ent->client;
    use = (cl->buttons & BUTTON_USE) != 0;
    pressed = (use && !f->use_down) || (!use && !f->use_down && (cl->latched_buttons & BUTTON_USE));
    f->use_down = use;
    attack = f->attack;
    f->attack = false;
    if (level.intermission_framenum || !ARS_FlareInHand(ent))
        return;

    if (pressed && level.framenum >= f->burst_next) {
        if (ARS_FlareBurst(ent))
            f->burst_next = level.framenum + FLARE_BURST_DELAY;
        else
            gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
    }

    if (!attack || level.framenum < f->next)
        return;
    shells = FindItem("Shells");
    idx = shells ? ITEM_INDEX(shells) : -1;
    if (idx >= 0 && !((int)dmflags->value & DF_INFINITE_AMMO)) {
        if (cl->pers.inventory[idx] < FLARE_SHELLS) {
            gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
            f->next = level.framenum + FLARE_REFIRE;
            return;
        }
        cl->pers.inventory[idx] -= FLARE_SHELLS;
    }
    f->next = level.framenum + FLARE_REFIRE;
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, start);
    start[2] += ent->viewheight - 6;
    VectorMA(start, 12, forward, start);
    ARS_FlareFire(ent, start, forward);
    gi.sound(ent, CHAN_WEAPON, gi.soundindex(FLARE_SOUND_FIRE), 1, ATTN_NORM, 0);
    // played a second time on another channel: the two add up, about twice as loud, and volume 1 is
    // the most one sound can have (his ask; the file is already at full scale)
    gi.sound(ent, CHAN_AUTO, gi.soundindex(FLARE_SOUND_FIRE), 1, ATTN_NORM, 0);
    PlayerNoise(ent, start, PNOISE_WEAPON);
}

// Enough shells for a flare (ars_select.c: a gun with no ammo cannot be chosen).
bool ARS_FlareAmmo(edict_t *ent)
{
    const gitem_t *shells = FindItem("Shells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !shells ||
           ent->client->pers.inventory[ITEM_INDEX(shells)] >= FLARE_SHELLS;
}

// g_spawn.c, at each map's start: the spike is named before anyone connects, because a client
// fetches only the models it is told of while it loads the map.
void ARS_FlarePrecache(void)
{
    if (ARS_Enabled())
        ARS_FlamePrecache();
    if (ARS_Enabled() && ARS_GunOn("riveter"))
        gi.modelindex(FLARE_MODEL);
}

// A slot's next player starts clean; the last one's flares go with them.
void ARS_FlareClear(edict_t *ent)
{
    ars_flare_t *f = ARS_Flare(ent);
    edict_t *e;
    int i;

    if (!f)
        return;
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
        if (ARS_IsFlare(e) && e->activator == ent)
            ARS_FlareFree(e);
    memset(f, 0, sizeof(*f));
}
