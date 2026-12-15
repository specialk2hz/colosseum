/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_saw.c -- key 1: the chainsaw (prototype, 2026-12-11).  The mission pack's Chainfist
// stands in for the model and sounds; under `arsenal 1` its own melee is replaced by this file.
// Off for a server with "chainsaw" in `arsenal_off`.
//
// Primary, held: the saw chews what is in front of it --
//   a player: steady damage while the blade stays on them
//   a wall:   the shooter climbs it
//   a rocket, grenade or bolt: knocked away along the shooter's aim, and it becomes the shooter's
// Alt-fire (+use): rev dash, a burst forward that hurts the first player run into.
// Sawing with an enemy near the crosshair but out of reach lunges at them, so the blade connects.
// All of it is paid in heat on the shared gauge: full heat stalls the saw until it has cooled.
// It runs once a server frame for a person (bots keep the stock Chainfist for now).
//
// Every number below is a draft to change after play.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define SAW_HEAT_TIME   7.0f    // seconds of sawing from cold to a stall
#define SAW_COOL_TIME   2.5f    // seconds from full heat to cold
#define SAW_STALL       1.5f    // seconds the saw is dead after a stall
#define SAW_REACH       100.0f  // the blade hurts from a little way off (the stock Chainfist: 64)
#define SAW_DAMAGE      10      // a server frame on a player: 100 a second, 100 health in about 1 s
#define SAW_CLIMB       0       // the wall climb: off (it got in the way of pressing an attack near walls); 1 brings it back
#define SAW_CLIMB_SPEED 240.0f  // upward speed while sawing into a wall
#define SAW_CLIMB_HEAT  2.0f    // climbing heats this many times faster: about 600 units of wall
#define SAW_DEFLECT_R   72.0f   // how near the blade a shot must be
#define SAW_DEFLECT_HEAT 0.25f  // heat a deflect adds (1 = full)
#define SAW_DASH_SPEED  750.0f
#define SAW_DASH_TIME   0.4f    // seconds the dash can hurt
#define SAW_DASH_DAMAGE 35
#define SAW_DASH_HEAT   0.3f
#define SAW_DASH_DELAY  2.0f    // seconds between dashes
#define SAW_LIFT        190.0f  // upward speed a dash gets on the ground: over 180 the player leaves the
                                // floor, so its friction cannot eat the dash (a hop about 22 units high)
#define SAW_LUNGE_RANGE 200.0f  // an enemy this near and close to the crosshair pulls the sawyer in
#define SAW_LUNGE_CONE  0.90f   // cosine of the angle off the crosshair (about 25 degrees)
#define SAW_LUNGE_SPEED 380.0f
#define SAW_LUNGE_TIME  0.4f    // seconds a lunge may pull
#define SAW_LUNGE_DELAY 1.0f    // seconds between lunges

typedef struct {
    float   heat;           // 0 cold .. 1 stall
    int     stall_until;    // framenum
    int     dash_until;
    int     dash_next;
    int     lunge_next;
    int     lunge_until;
    edict_t *lunge_ent;     // who the lunge is pulling toward
    bool    dash_hit;       // this dash has hurt someone
    bool    use_down;       // +use last frame
    bool    in_hand;
} ars_saw_t;

static ars_saw_t ars_saw[MAX_CLIENTS];

static ars_saw_t *ARS_Saw(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_saw[c] : NULL;
}

static bool ARS_SawInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_GunOn("chainsaw") && !(ent->flags & (FL_BOT | FL_BOTCLIENT)) && ent->health > 0 && !ent->deadflag &&
           cl->pers.weapon && !cl->newweapon && !Q_stricmp(cl->pers.weapon->pickup_name, "Chainfist") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// weapon_chainfist_fire asks: is the stock melee replaced for this player?
// p_client.c ClientThink, just before the pmove of one move command: with the saw in hand a person
// runs a little faster (SAW_RUN against the engine's 300), to close on people.  The engine's ground
// move cannot go past 300 by itself: it only adds speed below 300 and its friction pulls a faster
// runner back.  So at a full run along the keys the velocity handed to the engine is the wanted
// speed with that command's friction already added back, and the engine leaves it alone.  A client
// predicts 300, so the runner's own screen sits a few units behind where they are; steady, not felt
// as a jerk.  Not in a slide, a crouch, the air or water.
#define SAW_RUN         330.0f
void ARS_SawRun(edict_t *ent, pmove_t *pm)
{
    float dt = pm->cmd.msec * 0.001f, keep, speed, yaw, wx, wy, len;
    float top = ARS_SawInHand(ent) ? SAW_RUN : ARS_OverRun(ent);    // the saw, or Overburn warm or hot
    int i;

    if (top <= 0 || !ent->groundentity || pm->s.pm_type != PM_NORMAL || pm->cmd.upmove < 0 ||
        (pm->s.pm_flags & PMF_DUCKED) || ent->waterlevel >= 2 || ARS_Sliding(ent) || dt <= 0)
        return;
    yaw = ent->client->v_angle[YAW] * M_PI / 180;
    wx = cosf(yaw) * pm->cmd.forwardmove + sinf(yaw) * pm->cmd.sidemove;
    wy = sinf(yaw) * pm->cmd.forwardmove - cosf(yaw) * pm->cmd.sidemove;
    len = sqrtf(wx * wx + wy * wy);
    speed = sqrtf(ent->velocity[0] * ent->velocity[0] + ent->velocity[1] * ent->velocity[1]);
    if (len < 200 || speed < 200 || speed > top + 5)
        return;     // not running on the keys yet, or already faster by other means
    // The engine's own ground move, done here with a top speed of SAW_RUN: friction first, then the
    // push toward the keys.  (The first version only stretched the old velocity, which kept the old
    // heading: with the friction cancelled nothing wore the old direction away, so turns slid.)
    {
        float vx = ent->velocity[0], vy = ent->velocity[1], cur, add, acc;

        keep = 1 - 6 * dt;
        if (keep < 0.2f)
            keep = 0.2f;
        vx *= keep;
        vy *= keep;
        wx /= len;
        wy /= len;
        cur = vx * wx + vy * wy;
        add = top - cur;
        if (add > 0) {
            acc = 10 * dt * top;
            if (acc > add)
                acc = add;
            vx += acc * wx;
            vy += acc * wy;
        }
        // handed over with this command's friction added back, so the engine's own friction lands on it
        ent->velocity[0] = vx / keep;
        ent->velocity[1] = vy / keep;
    }
    for (i = 0; i < 2; i++)
        pm->s.velocity[i] = COORD2SHORT(ent->velocity[i]);
}

bool ARS_SawOwns(edict_t *ent)
{
    return ARS_GunOn("chainsaw") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

#define SAW_SOUND_IDLE "arsenal/saw_idle.wav"   // loops while the saw is held and not sawing (silent without the pack)

// Each weapon think, after the Chainfist has picked its sound: a stalled saw has no motor running.
// No sound, and the fire button is taken away so the gun does not swing.
void ARS_SawStalled(edict_t *ent)
{
    ars_saw_t *s = ARS_Saw(ent);

    if (!s || !ARS_SawOwns(ent))
        return;
    if (ent->client->weapon_sound == gi.soundindex("weapons/sawidle.wav"))
        ent->client->weapon_sound = gi.soundindex(SAW_SOUND_IDLE);     // our own idle, in the client pack
    if (level.framenum >= s->stall_until)
        return;
    ent->client->weapon_sound = 0;
    ent->client->buttons &= ~BUTTON_ATTACK;
    ent->client->latched_buttons &= ~BUTTON_ATTACK;
}

static void ARS_SawSparks(vec3_t pos, vec3_t dir)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPARKS);    // read by the client as a position and a direction
    gi.WritePosition(pos);
    gi.WriteDir(dir);
    gi.multicast(pos, MULTICAST_PVS);
}

// Shots near the blade and in front of it leave along the aim, as the shooter's own.
static int ARS_SawDeflect(edict_t *ent, vec3_t start, vec3_t forward)
{
    vec3_t blade, d, back;
    edict_t *e;
    float speed;
    int i, n = 0;

    VectorMA(start, 40, forward, blade);
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++) {
        if (!e->inuse || e->client || e->owner == ent || !e->touch || e->solid != SOLID_BBOX)
            continue;
        if (e->movetype != MOVETYPE_FLYMISSILE && e->movetype != MOVETYPE_BOUNCE)
            continue;
        if (e->clipmask != MASK_SHOT)
            continue;   // not a shot
        VectorSubtract(e->s.origin, blade, d);
        if (VectorLength(d) > SAW_DEFLECT_R)
            continue;
        VectorSubtract(e->s.origin, start, d);
        if (DotProduct(d, forward) < 0)
            continue;   // behind the saw
        speed = VectorLength(e->velocity);
        if (speed < 300)
            speed = 300;
        VectorScale(forward, speed, e->velocity);
        vectoangles(forward, e->s.angles);
        e->owner = ent;
        gi.linkentity(e);
        VectorNegate(forward, back);
        ARS_SawSparks(e->s.origin, back);
        n++;
    }
    return n;
}

// The melee lunge: sawing with an enemy near the crosshair but out of reach pulls the sawyer to them.
// It is a pull along the floor, renewed each frame for a moment and ended at the blade's reach: no
// lift, so the sawyer arrives in front of the enemy and not over them.
static edict_t *ARS_SawLungeTarget(edict_t *ent, vec3_t start, vec3_t forward)
{
    edict_t *e, *best = NULL;
    vec3_t centre, dir;
    float dist, dot, bestdot = SAW_LUNGE_CONE;
    trace_t tr;
    int i;

    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (!e->inuse || e == ent || !e->client || e->health < 1 || e->deadflag || !e->solid || !e->takedamage)
            continue;
        VectorMA(e->s.origin, 0.5f, e->mins, centre);
        VectorMA(centre, 0.5f, e->maxs, centre);
        VectorSubtract(centre, start, dir);
        dist = VectorNormalize(dir);
        if (dist > SAW_LUNGE_RANGE || dist < SAW_REACH)
            continue;   // too far, or already on the blade
        dot = DotProduct(dir, forward);
        if (dot < bestdot)
            continue;
        tr = gi.trace(start, NULL, NULL, centre, ent, MASK_SOLID);
        if (tr.fraction < 1 && tr.ent != e)
            continue;   // a wall between
        best = e;
        bestdot = dot;
    }
    return best;
}

static void ARS_SawLunge(edict_t *ent, ars_saw_t *s, vec3_t start, vec3_t forward)
{
    edict_t *e = s->lunge_ent;
    vec3_t dir;
    float dist, z;

    if (level.framenum >= s->lunge_until || !e || !e->inuse || e->health < 1) {
        s->lunge_ent = NULL;
        if (level.framenum < s->lunge_next || level.framenum < s->dash_until)
            return;
        if ((e = ARS_SawLungeTarget(ent, start, forward)) == NULL)
            return;
        s->lunge_ent = e;
        s->lunge_until = level.framenum + (int)(SAW_LUNGE_TIME * BASE_FRAMERATE);
        s->lunge_next = level.framenum + (int)(SAW_LUNGE_DELAY * BASE_FRAMERATE);
        gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/sawhit.wav"), 1, ATTN_NORM, 0);
    }
    VectorSubtract(e->s.origin, ent->s.origin, dir);
    dir[2] = 0;
    dist = VectorNormalize(dir);
    z = ent->velocity[2];
    if (dist <= SAW_REACH - 16) {    // there: stop pulling, and do not run on through
        ent->velocity[0] *= 0.3f;
        ent->velocity[1] *= 0.3f;
        s->lunge_ent = NULL;
        return;
    }
    VectorScale(dir, SAW_LUNGE_SPEED, ent->velocity);
    ent->velocity[2] = z;
}

// Once a server frame for each person.
void ARS_SawFrame(edict_t *ent)
{
    ars_saw_t *s = ARS_Saw(ent);
    gclient_t *cl;
    vec3_t forward, start, end, flat;
    vec3_t mins = { -8, -8, -8 }, maxs = { 8, 8, 8 };
    trace_t tr;
    bool sawing, use, pressed, stalled;
    float step = FRAMETIME;

    if (!s)
        return;
    cl = ent->client;
    use = (cl->buttons & BUTTON_USE) != 0;
    pressed = (use && !s->use_down) || (!use && !s->use_down && (cl->latched_buttons & BUTTON_USE));
    s->use_down = use;
    s->in_hand = !level.intermission_framenum && ARS_SawInHand(ent);
    stalled = level.framenum < s->stall_until;

    if (!s->in_hand) {      // put away: it only cools
        s->heat -= step / SAW_COOL_TIME;
        if (s->heat < 0)
            s->heat = 0;
        s->dash_until = 0;
        // Its idle loop goes with it.  The stock guns clear the looping sound as they fire or idle;
        // the mod's stand-ins that never fire (Riveter, flamethrower, Skeet Sweeper, saber) do not, so a
        // life that began with the saw kept its sound under the next gun.
        if (cl->weapon_sound && (!cl->pers.weapon || Q_stricmp(cl->pers.weapon->pickup_name, "Chainfist")) &&
            (cl->weapon_sound == gi.soundindex(SAW_SOUND_IDLE) || cl->weapon_sound == gi.soundindex("weapons/sawidle.wav") ||
             cl->weapon_sound == gi.soundindex("weapons/sawhit.wav")))
            cl->weapon_sound = 0;
        return;
    }

    AngleVectors(cl->v_angle, forward, NULL, NULL);
    VectorCopy(ent->s.origin, start);
    start[2] += ent->viewheight - 4;
    VectorMA(start, SAW_REACH, forward, end);

    // alt-fire: the rev dash
    if (pressed && !stalled && level.framenum >= s->dash_next) {
        VectorCopy(forward, flat);
        if (ent->groundentity && flat[2] < 0)
            flat[2] = 0;        // off the floor it goes along the floor, not into it
        VectorNormalize(flat);
        VectorScale(flat, SAW_DASH_SPEED, ent->velocity);
        if (ent->groundentity && ent->velocity[2] < SAW_LIFT)
            ent->velocity[2] = SAW_LIFT;    // the same dash a jump gave, without the jump
        ent->groundentity = NULL;
        s->dash_until = level.framenum + (int)(SAW_DASH_TIME * BASE_FRAMERATE);
        s->dash_next = level.framenum + (int)(SAW_DASH_DELAY * BASE_FRAMERATE);
        s->dash_hit = false;
        s->heat += SAW_DASH_HEAT;
        gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/sawhit.wav"), 1, ATTN_NORM, 0);
        PlayerNoise(ent, start, PNOISE_WEAPON);
    }
    if (level.framenum < s->dash_until && !s->dash_hit) {
        tr = gi.trace(start, mins, maxs, end, ent, MASK_SHOT);
        if (tr.ent && tr.ent != world && tr.ent->takedamage) {
            T_Damage(tr.ent, ent, ent, forward, tr.endpos, tr.plane.normal, SAW_DASH_DAMAGE, 200, 0, MOD_CHAINFIST);
            s->dash_hit = true;
        }
    }

    sawing = (cl->buttons & BUTTON_ATTACK) && !stalled;
    if (!sawing) {
        s->heat -= step / SAW_COOL_TIME;
        if (s->heat < 0)
            s->heat = 0;
        s->lunge_ent = NULL;
    } else {
        s->heat += step / SAW_HEAT_TIME;
        s->heat += SAW_DEFLECT_HEAT * ARS_SawDeflect(ent, start, forward);
        ARS_SawLunge(ent, s, start, forward);
        tr = gi.trace(start, mins, maxs, end, ent, MASK_SHOT);
        if (tr.fraction < 1 && tr.ent && tr.ent != world && tr.ent->takedamage) {
            T_Damage(tr.ent, ent, ent, forward, tr.endpos, tr.plane.normal, SAW_DAMAGE, 10, 0, MOD_CHAINFIST);
        } else if (tr.fraction < 1 && tr.ent && (tr.ent == world || tr.ent->solid == SOLID_BSP) &&
                   tr.plane.normal[2] > -0.5f && tr.plane.normal[2] < 0.5f) {
            // a wall, and only a wall (the map or a door, never a player or a body): up it goes
            if (SAW_CLIMB) {
                if (ent->velocity[2] < SAW_CLIMB_SPEED)
                    ent->velocity[2] = SAW_CLIMB_SPEED;
                ent->groundentity = NULL;
                s->heat += step / SAW_HEAT_TIME * (SAW_CLIMB_HEAT - 1);
            }
            ARS_SawSparks(tr.endpos, tr.plane.normal);
        }
    }

    if (s->heat >= 1) {
        s->heat = 1;
        s->stall_until = level.framenum + (int)(SAW_STALL * BASE_FRAMERATE);
        s->dash_until = 0;
        gi.sound(ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
    }
}

// The shared gauge: heat.
int ARS_SawGauge(edict_t *ent, const char **label)
{
    ars_saw_t *s = ARS_Saw(ent);

    if (!s || !s->in_hand || (s->heat <= 0 && level.framenum >= s->stall_until))
        return -1;
    *label = level.framenum < s->stall_until ? "STALLED" : "HEAT";
    return s->heat >= 1 ? 10 : (int)(s->heat * 10 + 0.5f);
}

void ARS_SawClear(edict_t *ent)
{
    ars_saw_t *s = ARS_Saw(ent);

    if (s)
        memset(s, 0, sizeof(*s));
}
