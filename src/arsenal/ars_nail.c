/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_nail.c -- key 4: the Nailgun (first version, 2026-12-15).
//
//   fire:   a fast stream of small nails, as the first Quake's.  A nail that hits a wall stays in it; one that hits a player
//           hurts them and stays in THEM for a while.
//   +use:   Recall.  Every nail of his comes flying back to him: one pulled out of a player tears
//           them again, one that crosses anybody on its way home goes through them, and each nail
//           that reaches him is back in the gun.
//   nails:  the gun has a fixed set of them and spends no ammunition.  Fired, a nail is out of the
//           gun until it is called back, so shooting on means recalling.
//   climb:  a nail driven into a wall at his own feet kicks him upward, so nailing downward along
//           a wall is a ladder made of ammunition.
//
// The nails in the gun are on the gauge.  It is an item of its own, `weapon_ars_nailgun` (the first
// arsenal gun that does not borrow a stock weapon: every one was taken); it wears the HyperBlaster's
// models until it has its own, and never fires as one (ARS_NailThink takes the fire button).  Bots
// are not given it.  Every number is a draft for play.

#include "../g_local.h"
#include "arsenal.h"

#define NAIL_RATE           10.0f   // nails a second (8 at first)
#define NAIL_SPEED          4000.0f     // close to a bullet: across a big room in a server frame
#define NAIL_OUT            20.0f   // it starts this far ahead of the eye
#define NAIL_DOWN           3.0f    // and this far under it, so it is seen leaving without covering the crosshair
#define NAIL_FLY_LIFE       30
#define NAIL_DAMAGE         16      // 160 a second, near Quake's super nailgun (9 at first: 72 a second)
#define NAIL_MAG            30      // ALL the nails the gun has: enough to kill three with room to miss (7 a kill).
                                    // No ammunition is spent; a nail fired is gone from the gun until Recall
                                    // brings it home, and that is the gun's balance.
#define NAIL_REGROW         10      // server frames for one LOST nail to come back by itself (one that met a wall
                                    // on its way home, flew into the sky, or sat in a player who died)
#define NAIL_WALL_LIFE      1000000 // a nail stays in a wall, or in a player, until it is called back
#define NAIL_BODY_LIFE      1000000
#define RECALL_SPEED        2600.0f     // 1600 at first
#define RECALL_RIP          20      // a nail pulled out of the player it was in
#define RECALL_THROUGH      20      // a nail going through somebody on its way home
#define RECALL_CATCH        48.0f   // this near its owner it is caught: a bullet back
#define RECALL_LIFE         40      // server frames a nail tries to come home
#define RECALL_WAIT         5       // server frames between recalls
#define CLIMB_REACH         80.0f   // a nail in a wall this near his body, below its middle, lifts him
#define CLIMB_UP            270.0f
#define NAIL_MODEL          "models/objects/arsnail/tris.md2"   // tools/arsenal/mknail.py, in the client pack
// Sounds of our own, in the client pack (silent without it).
#define NAIL_SOUND_FIRE     "arsenal/nailgun_fire.wav"
#define NAIL_SOUND_STICK    "arsenal/nailgun_stick.wav"     // a nail going into a wall, every other one
#define NAIL_SOUND_RECALL   "arsenal/nailgun_recall.wav"
#define NAIL_SOUND_CATCH    "arsenal/nailgun_catch.wav"

enum { NAIL_FLYING, NAIL_WALL, NAIL_BODY, NAIL_HOME };  // edict style

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_NailThink
    bool    use_was;
    float   owed;       // nails owed, carried between server frames
    int     next;       // framenum the next recall may happen
    int     dry_next;
    int     caught;     // framenum of the last catch sound
    bool    ready;      // the magazine has been filled for this player
    int     mag;        // nails in the gun
    int     regrow;     // framenum a lost nail comes back
} ars_nail_t;

static ars_nail_t ars_nl[MAX_CLIENTS];

void ars_nail_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
void ars_nail_think(edict_t *self);

static ars_nail_t *ARS_Nl(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_nl[c] : NULL;
}

static bool ARS_NailOwns(edict_t *ent)
{
    return ARS_GunOn("nailgun") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_NailInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_NailOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Nailgun") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_ArsNailgun, before it looks at the fire button.
void ARS_NailThink(edict_t *ent)
{
    ars_nail_t *r = ARS_Nl(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_NailOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_IsNail(edict_t *e)
{
    return e->inuse && e->classname && !strcmp(e->classname, "ars_nail");
}

// The gun is never out of ammunition: its nails are its own.
bool ARS_NailAmmo(edict_t *ent)
{
    (void)ent;
    return true;
}

static void ARS_NailSparks(vec3_t pos, const vec3_t dir)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_GUNSHOT);
    gi.WritePosition(pos);
    gi.WriteDir(dir ? dir : vec3_origin);
    gi.multicast(pos, MULTICAST_PVS);
}

// How many nails of his are out of the gun (flying, in walls, in players, coming home), and the oldest.
static int ARS_NailsOut(edict_t *by, edict_t **oldest)
{
    edict_t *e;
    int i, n = 0;

    if (oldest)
        *oldest = NULL;
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
        if (ARS_IsNail(e) && e->activator == by) {
            n++;
            if (oldest && (!*oldest || e->timestamp < (*oldest)->timestamp))
                *oldest = e;
        }
    return n;
}

static void ARS_NailStay(edict_t *self, int style, int life)
{
    self->style = style;
    self->movetype = MOVETYPE_NONE;
    self->solid = SOLID_NOT;
    self->touch = NULL;
    self->owner = NULL;
    VectorClear(self->velocity);
    self->timestamp = level.framenum;
    self->count = level.framenum + life;
    self->think = ars_nail_think;
    self->nextthink = level.framenum + 1;
    gi.linkentity(self);
}

void ars_nail_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    edict_t *by = self->activator;
    vec3_t d;

    if (other == self->owner || ARS_IsNail(other))
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        G_FreeEdict(self);
        return;
    }
    if (!by || !by->inuse)
        by = world;
    if (other->takedamage) {
        T_Damage(other, self, by, self->velocity, self->s.origin, plane ? plane->normal : vec3_origin,
                 NAIL_DAMAGE, 2, 0, MOD_MACHINEGUN);
        if (!other->client || !other->inuse || other->health <= 0 || by == world) {
            G_FreeEdict(self);
            return;
        }
        // it stays in them, where it went in, and goes where they go
        self->enemy = other;
        VectorSubtract(self->s.origin, other->s.origin, self->pos2);
        ARS_NailStay(self, NAIL_BODY, NAIL_BODY_LIFE);
        return;
    }
    // a wall: it stays, a hair outside the surface (an entity inside a wall is sent to nobody)
    if (plane)
        VectorMA(self->s.origin, 1, plane->normal, self->s.origin);
    ARS_NailSparks(self->s.origin, plane ? plane->normal : NULL);
    if ((self - g_edicts) & 1)
        gi.sound(self, CHAN_AUTO, gi.soundindex(NAIL_SOUND_STICK), 0.7f, ATTN_NORM, 0);
    // The climb: driven into an upright wall at his own feet, it kicks him up.  Only below the
    // middle of his body, so a fight beside a wall never lifts anybody (the chainsaw's lesson).
    if (by != world && by->client && by->health > 0 && plane && fabsf(plane->normal[2]) < 0.7f) {
        VectorSubtract(self->s.origin, by->s.origin, d);
        if (d[2] < 0 && VectorLength(d) <= CLIMB_REACH && by->velocity[2] < CLIMB_UP) {
            by->velocity[2] = CLIMB_UP;
            by->groundentity = NULL;
        }
    }
    if (by == world) {
        G_FreeEdict(self);
        return;
    }
    ARS_NailStay(self, NAIL_WALL, NAIL_WALL_LIFE);
}

// A nail that is not simply flying: waiting in a wall, riding a player, or coming home.
void ars_nail_think(edict_t *self)
{
    edict_t *by = self->activator, *v;
    ars_nail_t *r;
    vec3_t to, d, next;
    trace_t tr;
    float dist, step;

    self->nextthink = level.framenum + 1;
    if (self->style == NAIL_FLYING || level.framenum >= self->count || !by || !by->inuse || !by->client) {
        G_FreeEdict(self);
        return;
    }
    if (self->style == NAIL_WALL)
        return;
    if (self->style == NAIL_BODY) {
        v = self->enemy;
        if (!v || !v->inuse || v->health <= 0 || v->deadflag) {
            G_FreeEdict(self);
            return;
        }
        VectorAdd(v->s.origin, self->pos2, self->s.origin);
        gi.linkentity(self);
        return;
    }
    // coming home
    if (by->health <= 0 || by->deadflag) {
        G_FreeEdict(self);
        return;
    }
    VectorCopy(by->s.origin, to);
    to[2] += by->viewheight * 0.5f;
    VectorSubtract(to, self->s.origin, d);
    dist = VectorNormalize(d);
    step = RECALL_SPEED * FRAMETIME;
    if (dist <= step + RECALL_CATCH) {     // caught: a bullet back
        r = ARS_Nl(by);
        if (r && r->mag < NAIL_MAG)
            r->mag++;       // back in the gun
        if (r && level.framenum - r->caught >= 2) {
            gi.sound(by, CHAN_ITEM, gi.soundindex(NAIL_SOUND_CATCH), 1, ATTN_NORM, 0);
            r->caught = level.framenum;
        }
        G_FreeEdict(self);
        return;
    }
    VectorMA(self->s.origin, step, d, next);
    tr = gi.trace(self->s.origin, NULL, NULL, next, by, MASK_SHOT);
    if (tr.fraction < 1 && tr.ent && tr.ent->takedamage) {
        if (tr.ent != self->enemy) {    // through whoever is in the way, once each
            T_Damage(tr.ent, self, by, d, tr.endpos, tr.plane.normal, RECALL_THROUGH, 2, 0, MOD_MACHINEGUN);
            self->enemy = tr.ent;
        }
    } else if (tr.fraction < 1) {       // a wall between it and him: it is lost
        ARS_NailSparks(tr.endpos, tr.plane.normal);
        G_FreeEdict(self);
        return;
    }
    VectorCopy(next, self->s.origin);
    VectorNegate(d, to);                // it flies head first, as it left
    vectoangles(to, self->s.angles);
    gi.linkentity(self);
}

// One nail: a small steel needle that leaves from the eye's line, a little ahead and a hair under
// it, and flies dead straight along the view.  Nothing else.  (Tried and dropped: a barrel offset,
// nails converging on the crosshair's trace point, a start placed ahead along the shooter's
// velocity, left and right barrels in turn, scatter, an instant hit.  A nailgun shoots straight.)
static void ARS_NailFire(edict_t *ent, vec3_t eye, vec3_t forward, vec3_t up)
{
    edict_t *n = G_Spawn();
    vec3_t start;
    trace_t tr;

    VectorMA(eye, NAIL_OUT, forward, start);
    VectorMA(start, -NAIL_DOWN, up, start);
    tr = gi.trace(eye, NULL, NULL, start, ent, MASK_SHOT);
    if (tr.fraction < 1)
        VectorCopy(eye, start);     // against a wall or a player: it starts at the eye and hits at once
    n->classname = "ars_nail";
    n->owner = ent;
    n->activator = ent;
    n->style = NAIL_FLYING;
    n->movetype = MOVETYPE_FLYMISSILE;
    n->clipmask = MASK_SHOT;        // with the solid and the touch, what the blades know a shot by
    n->solid = SOLID_BBOX;
    n->s.modelindex = gi.modelindex(NAIL_MODEL);
    VectorCopy(start, n->s.origin);
    VectorCopy(start, n->s.old_origin);
    VectorScale(forward, NAIL_SPEED, n->velocity);
    vectoangles(forward, n->s.angles);
    n->touch = ars_nail_touch;
    n->think = ars_nail_think;      // in flight its think is its end
    n->nextthink = level.framenum + NAIL_FLY_LIFE;
    n->count = 0;
    gi.linkentity(n);
}

// Once a server frame for each person.
void ARS_NailFrame(edict_t *ent)
{
    ars_nail_t *r = ARS_Nl(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye;
    edict_t *e;
    bool attack, use, press, dry = false;
    int shots, i, n;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    press = use && !r->use_was;
    r->use_was = use;
    if (!r->ready) {
        r->ready = true;
        r->mag = NAIL_MAG;
    }
    // A nail that is neither in the gun nor anywhere in the world is lost; those come back one at
    // a time.  It runs whatever gun is in hand.
    n = r->mag + ARS_NailsOut(ent, NULL);
    if (n >= NAIL_MAG)
        r->regrow = level.framenum + NAIL_REGROW;
    else if (level.framenum >= r->regrow) {
        r->mag++;
        r->regrow = level.framenum + NAIL_REGROW;
    }
    if (level.intermission_framenum || !ARS_NailInHand(ent)) {
        r->owed = 0;
        return;
    }
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    if (press && level.framenum >= r->next) {
        n = 0;
        for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++) {
            if (!ARS_IsNail(e) || e->activator != ent || (e->style != NAIL_WALL && e->style != NAIL_BODY))
                continue;
            if (e->style == NAIL_BODY && e->enemy && e->enemy->inuse && e->enemy->health > 0)
                T_Damage(e->enemy, e, ent, vec3_origin, e->s.origin, vec3_origin, RECALL_RIP, 0, 0, MOD_MACHINEGUN);
            else
                e->enemy = NULL;
            e->style = NAIL_HOME;       // e->enemy stays: it does not go through them a second time
            e->count = level.framenum + RECALL_LIFE;
            e->nextthink = level.framenum + 1;
            n++;
        }
        if (n) {
            gi.sound(ent, CHAN_AUTO, gi.soundindex(NAIL_SOUND_RECALL), 1, ATTN_NORM, 0);
            r->next = level.framenum + RECALL_WAIT;
        } else
            dry = true;
    }
    if (attack) {
        r->owed += NAIL_RATE * FRAMETIME;
        shots = (int)r->owed;
        r->owed -= shots;

        for (i = 0; i < shots; i++) {
            if (r->mag < 1) {       // every nail is out: call them back
                dry = true;
                break;
            }
            r->mag--;
            ARS_NailFire(ent, eye, forward, up);    // one that hits nothing is lost, and regrows
            gi.sound(ent, CHAN_WEAPON, gi.soundindex(NAIL_SOUND_FIRE), 1, ATTN_NORM, 0);
            // No view kick.  A kick tilts the picture and not the aim, so with fire held the
            // crosshair sat a degree above where the nails went: 17 units low at 1000.
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        }
    } else
        r->owed = 0;
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: nails in the gun.
int ARS_NailGauge(edict_t *ent, const char **label)
{
    if (!ARS_Nl(ent) || !ARS_NailInHand(ent))
        return -1;
    *label = "NAILS";
    return (ARS_Nl(ent)->mag * 10 + NAIL_MAG - 1) / NAIL_MAG;
}

// A slot's next player starts clean; the last one's nails go with them.
void ARS_NailClear(edict_t *ent)
{
    ars_nail_t *r = ARS_Nl(ent);
    edict_t *e;
    int i;

    if (!r)
        return;
    memset(r, 0, sizeof(*r));
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++)
        if (ARS_IsNail(e) && e->activator == ent)
            G_FreeEdict(e);
}

// g_spawn.c: a map starts.
void ARS_NailPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("nailgun")) {
        gi.modelindex(NAIL_MODEL);
        gi.soundindex(NAIL_SOUND_FIRE);
        gi.soundindex(NAIL_SOUND_STICK);
        gi.soundindex(NAIL_SOUND_RECALL);
        gi.soundindex(NAIL_SOUND_CATCH);
    }
}
