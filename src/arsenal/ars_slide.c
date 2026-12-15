/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_slide.c -- a crouch slide (test, 2026-12-13).  Off unless `arsenal_slide 1`.
//
// Running fast and holding crouch, a player slides: they keep their speed, lose it slowly, gain it
// downhill, and steer by looking.  Releasing crouch ends it; a jump ends it and keeps the speed.
//
// Stock clients know no such movement, and the mod may change neither the client nor the server
// program, so the server moves the sliding player by itself and tells their client not to predict
// (PMF_NO_PREDICTION, as the stock grappling hook does): while sliding, their own movement is shown
// as the server reports it, a moment late; looking and shooting are not delayed.
// The move itself is the engine's own ground move, with its friction cancelled: each move command the
// slide hands it the velocity it wants, raised by what the friction is about to take off.  (Its "water
// jump" state, which carries a player along with no friction, was tried first: the engine ends that
// state the moment the player stands on solid ground, so nothing happened.)
//
// Every number is a draft, and a cvar so it can be tuned on a running server.

#include "../g_local.h"
#include "arsenal.h"

typedef struct {
    bool    on;
    bool    nopred;     // we raised PMF_NO_PREDICTION and must take it down
    float   yaw;        // the view's yaw at the last command
    float   rate;       // how fast the view is turning, degrees a second, smoothed
    int     boosted;    // framenum of the last starting push
    bool    gliding;    // sliding on the ground at the last command (not in the air between two slides)
    bool    heard;      // the slide sound is playing
    float   off;        // mode 2: the slide's direction minus the view's, degrees (180 = sliding backwards)
    bool    kick;       // a ground slide began since the last server frame
    float   own;        // mode 2: the speed the slide would have without the move keys' push; it ends by this
    float   age;        // mode 2: seconds this slide has been on the floor since it began or last landed
    bool    spent;      // mode 2: the slide ran out with crouch still held; no new one until crouch is let go
} ars_slide_t;

#define SLIDE_SOUND         "arsenal/slide.wav"    // our own, in the client pack: a slide begins, or goes on after a hop
// A channel of its own on the player (5 to 7 are used by nothing in Quake 2), sent by reliable
// message: an ordinary sound travels in the unreliable packet and can be left out when that is full
// or lost, and this one did not always play.
#define SLIDE_CHAN          (5 | CHAN_RELIABLE)
#define SLIDE_SILENCE       "arsenal/silence.wav"  // a moment of nothing on the same channel: cuts the slide sound short
#define SLIDE_HOVER         2.0f    // mode 2: how far above the floor a slider floats
#define SLIDE_WISHSPEED     300.0f  // a run's speed: what the move keys accelerate toward
#define SLIDE_PM_FRICTION   6.0f    // the engine's ground friction (Q2PRO pmoveParams friction)

static ars_slide_t ars_sl[MAX_CLIENTS];

static cvar_t *sl_on, *sl_start, *sl_end, *sl_friction, *sl_turn, *sl_slope, *sl_carve, *sl_max, *sl_accel, *sl_sweet, *sl_boost, *sl_view, *sl_mode, *sl_carvetime;

static ars_slide_t *ARS_Sl(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_sl[c] : NULL;
}

static bool ARS_SlideEnabled(void)
{
    if (!sl_on) {
        sl_on = gi.cvar("arsenal_slide", "0", 0);
        sl_start = gi.cvar("arsenal_slide_start", "220", 0);        // speed needed to begin one
        sl_end = gi.cvar("arsenal_slide_end", "90", 0);             // it ends below this
        sl_friction = gi.cvar("arsenal_slide_friction", "220", 0);  // speed lost a second on the flat
        sl_turn = gi.cvar("arsenal_slide_turn", "150", 0);          // degrees a second it can be steered
        sl_slope = gi.cvar("arsenal_slide_slope", "1", 0);          // share of gravity a slope gives
        sl_carve = gi.cvar("arsenal_slide_carve", "2.5", 0);        // speed gained for each degree the view turns
        sl_max = gi.cvar("arsenal_slide_max", "600", 0);            // the slide's top speed, however it was reached
        sl_accel = gi.cvar("arsenal_slide_accel", "0", 0);          // Quake's acceleration from the move keys while sliding; 0 = none
        sl_sweet = gi.cvar("arsenal_slide_sweet", "180", 0);        // the hardest turn that counts, degrees a second
        sl_carvetime = gi.cvar("arsenal_slide_carvetime", "1.2", 0); // mode 2: seconds a slide can carve before a hop is needed (0 = no limit)
        sl_boost = gi.cvar("arsenal_slide_boost", "160", 0);        // speed a slide starts with on top of the run's
        sl_mode = gi.cvar("arsenal_slide_mode", "2", 0);            // 1: the server moves the slider; 2: they hover, their client predicts it
        sl_view = gi.cvar("arsenal_slide_view", "10", 0);           // eye height in a slide (standing 22, crouched -2)
    }
    return ARS_Enabled() && sl_on->integer;
}

static void ARS_SlideStop(edict_t *ent, ars_slide_t *s, pmove_t *pm)
{
    s->on = false;
    s->gliding = false;
    if (s->nopred) {
        s->nopred = false;
        ent->client->ps.pmove.pm_flags &= ~PMF_NO_PREDICTION;
        if (pm)
            pm->s.pm_flags &= ~PMF_NO_PREDICTION;
    }
}

// Mode 2, the smooth one.  The slider floats a hair above the floor with their own gravity at zero.
// To the engine's movement code -- the server's and the copy in every client -- that is a player in
// the air: no ground friction, Quake's air steering from the move keys, and it all runs on the
// player's own screen without waiting for the server (gravity is part of what a client is told about
// itself).  The server only trims the velocity each command: the slide's slowing, the carve's push,
// the turn toward the view, and the height that keeps them at the floor over slopes and steps.
// Those trims are small, so the client's guess is nearly right and the corrections are not felt as
// in mode 1, where the client does not guess at all.  Others see the slider as a player in the air.
static void ARS_SlideHover(edict_t *ent, pmove_t *pm, ars_slide_t *s, float dt)
{
    vec3_t down, n, pull;
    trace_t tr;
    float speed, yaw, cur, diff, step, keep, gap, vz;
    int i;

    if (s->nopred) {    // left over from mode 1
        s->nopred = false;
        pm->s.pm_flags &= ~PMF_NO_PREDICTION;
    }
    VectorCopy(ent->s.origin, down);
    down[2] -= 40;
    tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, down, ent, MASK_PLAYERSOLID);
    gap = tr.fraction * 40;

    if (pm->cmd.upmove >= 0) {      // crouch let go, or jump pressed with it: a jump, at full speed
        if (s->on && tr.fraction < 1 && !tr.startsolid) {
            for (i = 0; i < 3; i++)
                pm->s.origin[i] = COORD2SHORT(tr.endpos[i]);    // feet on the floor, so the engine lets them jump
            pm->cmd.upmove = 200;
            pm->s.pm_flags &= ~(PMF_JUMP_HELD | PMF_TIME_LAND);
        }
        s->spent = false;
        ARS_SlideStop(ent, s, pm);
        return;
    }
    speed = sqrtf(ent->velocity[0] * ent->velocity[0] + ent->velocity[1] * ent->velocity[1]);
    if (!s->on) {
        if (!ent->groundentity || speed < sl_start->value || s->spent)
            return;
        // Which way they slide against the way they look, kept for the whole slide: a slide begun
        // running backwards or sideways stays one, and turning the view still steers it.
        s->off = atan2f(ent->velocity[1], ent->velocity[0]) * 180 / M_PI - ent->client->v_angle[YAW];
        while (s->off > 180) s->off -= 360;
        while (s->off < -180) s->off += 360;
        if (fabsf(s->off) < 60)
            s->off = 0;
        if (level.framenum - s->boosted > 20) {
            speed += sl_boost->value;
            s->boosted = level.framenum;
            s->rate = 0;
        }
        s->own = speed;
        s->age = 0;     // a new slide, or the same one landing from a hop: the carve is fresh
    }
    if (tr.fraction >= 1 || tr.startsolid || tr.plane.normal[2] < 0.7f || gap > 24 || speed < 1 || dt <= 0) {
        ARS_SlideStop(ent, s, pm);  // the floor ends: they fall, with their speed
        return;
    }

    yaw = ent->client->v_angle[YAW];
    cur = atan2f(ent->velocity[1], ent->velocity[0]) * 180 / M_PI;
    diff = yaw + s->off - cur;
    while (diff > 180) diff -= 360;
    while (diff < -180) diff += 360;
    // eased: the turn is quick when far off and gentle near the mark, never a sudden full-rate swing
    // that stops dead -- sudden changes are what the slider's own screen cannot guess
    step = diff * 8;
    step = step > sl_turn->value ? sl_turn->value : step < -sl_turn->value ? -sl_turn->value : step;
    diff = step * dt;
    keep = s->rate < sl_sweet->value ? s->rate : sl_sweet->value;
    // Carving alone must not carry a slide for ever: turning gives its full push for a while after
    // the slide touches down, then fades to nothing over the last third of that time.  After that
    // only the slide's slowing is left, and the way to go on is a hop -- every landing is fresh.
    s->age += dt;
    if (sl_carvetime->value > 0) {
        float left = (sl_carvetime->value - s->age) / (sl_carvetime->value / 3);

        keep *= left > 1 ? 1 : left < 0 ? 0 : left;
    }
    s->own -= speed;    // whatever this command adds to or takes from the speed, the slide's own speed gets too
    speed += sl_carve->value * keep * dt;
    cur = (cur + diff) * M_PI / 180;

    VectorCopy(tr.plane.normal, n);
    VectorSet(pull, 0, 0, -sv_gravity->value * sl_slope->value);
    VectorMA(pull, -DotProduct(pull, n), n, pull);
    speed += (pull[0] * cosf(cur) + pull[1] * sinf(cur)) * dt;
    {   // the brake: the move keys held against the way they slide (the back key in a forward slide)
        float vy = yaw * M_PI / 180, wx, wy;
        wx = cosf(vy) * pm->cmd.forwardmove + sinf(vy) * pm->cmd.sidemove;
        wy = sinf(vy) * pm->cmd.forwardmove - cosf(vy) * pm->cmd.sidemove;
        keep = sqrtf(wx * wx + wy * wy);
        keep = keep > 1 && (wx * cosf(cur) + wy * sinf(cur)) / keep < -0.5f ? 5 : 1;
    }
    speed -= sl_friction->value * dt * keep;
    s->own += speed;
    if (speed > sl_max->value)
        speed = sl_max->value;
    if (s->own > speed)
        s->own = speed;
    // To the engine the slider is in the air, and in the air it speeds a player up toward a held move
    // key, to running speed at most.  That push is left alone, because the slider's own screen
    // guesses it too (taking it away each command made the slide jerky).  But it must not keep a
    // slide alive: with forward held the real speed settled at a run and the slide never ended.  So
    // the slide ends by its OWN speed, the one it would have without the keys, and once it has run
    // out with crouch still held there is no new slide until crouch is let go.
    if (speed < sl_end->value || s->own < sl_end->value) {
        s->spent = true;
        ARS_SlideStop(ent, s, pm);
        return;
    }

    vz = (SLIDE_HOVER - gap) * 12;      // eased toward the hover height: down a slope, up over a rise
    vz = vz > 200 ? 200 : vz < -400 ? -400 : vz;
    ent->velocity[0] = cosf(cur) * speed;
    ent->velocity[1] = sinf(cur) * speed;
    ent->velocity[2] = vz;
    for (i = 0; i < 3; i++)
        pm->s.velocity[i] = COORD2SHORT(ent->velocity[i]);
    if (gap < 0.5f)
        pm->s.origin[2] += COORD2SHORT(SLIDE_HOVER);    // off the floor as it begins
    pm->s.gravity = 0;
    if (!s->gliding)
        s->kick = true;
    s->gliding = true;
    s->on = true;
}

// p_client.c ClientThink, just before the pmove of one move command.
void ARS_SlidePre(edict_t *ent, pmove_t *pm)
{
    ars_slide_t *s = ARS_Sl(ent);
    vec3_t down, n, pull;
    trace_t tr;
    float dt, speed, yaw, cur, diff, step, keep, fwd, side, len, wx, wy, vx, vy, add, acc;

    if (!s)
        return;
    if (!ARS_SlideEnabled() || (ent->flags & (FL_BOT | FL_BOTCLIENT)) || ent->health <= 0 || ent->deadflag ||
        pm->s.pm_type != PM_NORMAL || G_IsObserver(ent) || ent->waterlevel >= 2 || level.intermission_framenum ||
        ARS_SpinHolding(ent)) {    // nor while the Spin-up is firing
        if (ARS_SpinHolding(ent) && (s->on || s->gliding))
            s->spent = true;        // a slide the gun cut short does not start over by itself: crouch again
        ARS_SlideStop(ent, s, pm);
        return;
    }
    dt = pm->cmd.msec * 0.001f;
    // how fast they are turning their view: the carve's measure
    diff = ent->client->v_angle[YAW] - s->yaw;
    while (diff > 180) diff -= 360;
    while (diff < -180) diff += 360;
    s->yaw = ent->client->v_angle[YAW];
    if (dt > 0) {
        keep = dt * 8 > 1 ? 1 : dt * 8;
        s->rate += (fabsf(diff) / dt - s->rate) * keep;
    }
    if (sl_mode->integer == 2) {
        ARS_SlideHover(ent, pm, s, dt);
        return;
    }
    if (pm->cmd.upmove >= 0) {
        // Crouch is no longer held.  A client sends one number for up and down, so crouch held with
        // jump pressed reads the same as crouch let go: out of a slide both are a jump, at full speed
        // (plain Quake 2 would only stand the player up).
        if (s->on && ent->groundentity) {
            pm->cmd.upmove = 200;
            pm->s.pm_flags &= ~(PMF_JUMP_HELD | PMF_TIME_LAND);
        }
        ARS_SlideStop(ent, s, pm);
        return;
    }
    speed = sqrtf(ent->velocity[0] * ent->velocity[0] + ent->velocity[1] * ent->velocity[1]);
    if (!s->on && (!ent->groundentity || speed < sl_start->value))
        return;
    if (!s->on && ent->groundentity && level.framenum - s->boosted > 20) {
        speed += sl_boost->value;   // a slide starts with a push; not again for two seconds, or hops would stack it
        s->boosted = level.framenum;
        s->rate = 0;
    }
    if (!ent->groundentity) {       // in the air for a moment (a bump, a ledge): the engine's own air
        s->on = true;               // move, and the slide goes on where they land
        s->gliding = false;
        pm->s.pm_flags |= PMF_NO_PREDICTION;
        s->nopred = true;
        return;
    }
    if (speed < 1 || dt <= 0) {
        ARS_SlideStop(ent, s, pm);
        return;
    }

    // steering: the way they slide turns toward the way they look
    yaw = ent->client->v_angle[YAW];
    cur = atan2f(ent->velocity[1], ent->velocity[0]) * 180 / M_PI;
    diff = yaw - cur;
    while (diff > 180) diff -= 360;
    while (diff < -180) diff += 360;
    step = sl_turn->value * dt;
    diff = diff > step ? step : diff < -step ? -step : diff;
    // Carving: a slide loses speed, and only turning gives it back -- the harder the turn, the more.
    // The push grows with how fast the view turns, up to a hardest turn that counts
    // (arsenal_slide_sweet); a gentle arc loses speed more slowly, a hard one builds it.
    // (First version: one best turning rate, less on either side of it.  He wanted harder = faster.)
    if (speed < sl_max->value) {
        keep = s->rate < sl_sweet->value ? s->rate : sl_sweet->value;
        speed += sl_carve->value * keep * dt;
        if (speed > sl_max->value)
            speed = sl_max->value;
    }
    cur = (cur + diff) * M_PI / 180;

    // The move keys push as they do in Quake's air: toward the wished direction, only as far as the
    // speed along it is short of a run's.  With so little friction a strafe held into a turn builds
    // speed, as strafe jumping does.  (How QC:DE's slide works, seen in Q-Zandronum's source: low
    // friction plus this acceleration.  Written here from the description; none of its code is used.)
    fwd = pm->cmd.forwardmove;
    side = pm->cmd.sidemove;
    len = sqrtf(fwd * fwd + side * side);
    if (sl_accel->value > 0 && len > 1) {
        yaw *= M_PI / 180;
        wx = (cosf(yaw) * fwd + sinf(yaw) * side) / len;    // forward (cos, sin), right (sin, -cos)
        wy = (sinf(yaw) * fwd - cosf(yaw) * side) / len;
        vx = cosf(cur) * speed;
        vy = sinf(cur) * speed;
        add = SLIDE_WISHSPEED - (vx * wx + vy * wy);
        if (add > 0) {
            acc = sl_accel->value * SLIDE_WISHSPEED * dt;
            if (acc > add)
                acc = add;
            vx += wx * acc;
            vy += wy * acc;
            speed = sqrtf(vx * vx + vy * vy);
            if (speed > sl_max->value)
                speed = sl_max->value;
            cur = atan2f(vy, vx);
        }
    }

    // a slope pulls: gravity's part along the floor's plane, as far as it points the way they slide
    VectorCopy(ent->s.origin, down);
    down[2] -= 8;
    tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, down, ent, MASK_PLAYERSOLID);
    if (tr.fraction < 1 && !tr.startsolid && tr.plane.normal[2] >= 0.7f) {
        VectorCopy(tr.plane.normal, n);
        VectorSet(pull, 0, 0, -sv_gravity->value * sl_slope->value);
        VectorMA(pull, -DotProduct(pull, n), n, pull);
        speed += (pull[0] * cosf(cur) + pull[1] * sinf(cur)) * dt;
    }
    speed -= sl_friction->value * dt * (pm->cmd.forwardmove < 0 ? 5 : 1);     // the back key brakes
    if (speed > sl_max->value)
        speed = sl_max->value;      // a hard top speed: carving, slopes and hops in all end here
    if (speed < sl_end->value) {
        ARS_SlideStop(ent, s, pm);
        return;
    }

    // The engine's ground move takes its friction off first (speed x (1 - friction x time), friction 6)
    // and, with no move keys, adds nothing: the velocity handed to it is the wanted one with that
    // friction counted back in, so what it moves with is the slide's.
    keep = 1 - SLIDE_PM_FRICTION * dt;
    if (keep < 0.2f)
        keep = 0.2f;    // a very long command: let it slow a little rather than explode
    ent->velocity[0] = cosf(cur) * speed;
    ent->velocity[1] = sinf(cur) * speed;
    pm->s.velocity[0] = COORD2SHORT(ent->velocity[0] / keep);
    pm->s.velocity[1] = COORD2SHORT(ent->velocity[1] / keep);
    pm->s.pm_flags |= PMF_NO_PREDICTION;
    pm->cmd.forwardmove = 0;
    pm->cmd.sidemove = 0;
    if (!s->gliding)
        s->kick = true;
    s->gliding = true;
    s->on = true;
    s->nopred = true;
}

// p_client.c ClientThink, after the pmove set the eye height: a slide is a low run, not a crouch, so
// the eyes stay higher than a crouch's (the body is still the crouched one).
void ARS_SlidePost(edict_t *ent)
{
    ars_slide_t *s = ARS_Sl(ent);

    if (!s || !s->on || !sl_view)
        return;
    if (sl_mode->integer == 2 ? s->gliding : ent->viewheight < sl_view->value)
        ent->viewheight = sl_view->value;   // mode 2 stands the body up: the eyes come down to the slide's height
}

// Once a server frame for each person (ars_select.c): the slide is heard while it lasts.  The sound
// starts when a ground slide begins or goes on after a hop, and is cut when the slide stops or leaves
// the ground.  (It was first started from the move command itself and did not always play.)
void ARS_SlideFrame(edict_t *ent)
{
    ars_slide_t *s = ARS_Sl(ent);
    bool now;

    if (!s)
        return;
    now = s->on && s->gliding && ent->health > 0 && !ent->deadflag;
    if (s->kick) {              // a slide began since the last frame, however short its time on the ground
        gi.sound(ent, SLIDE_CHAN, gi.soundindex(SLIDE_SOUND), 1, ATTN_NORM, 0);
        s->heard = true;
    } else if (!now && s->heard) {
        gi.sound(ent, SLIDE_CHAN, gi.soundindex(SLIDE_SILENCE), 1, ATTN_NORM, 0);
        s->heard = false;
    }
    s->kick = false;
}

// p_view.c: the view does not bob and no footsteps sound while a player slides on the ground.
bool ARS_Sliding(edict_t *ent)
{
    ars_slide_t *s = ARS_Sl(ent);

    return s && s->on && s->gliding;
}

void ARS_SlideClear(edict_t *ent)
{
    ars_slide_t *s = ARS_Sl(ent);

    if (s)
        memset(s, 0, sizeof(*s));
}
