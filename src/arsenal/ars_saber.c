/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_saber.c -- key 1: the saber (prototype, 2026-12-12).  It has no gun model: the blade
// is two beams drawn from the player's hand, a bright core inside a wider one, that sit ahead of the
// player and sweep across the view on a swing.  The Ion Ripper stands in as the inventory item only;
// under `arsenal 1` it never fires, and its view model is hidden.
// Off for a server with "saber" in `arsenal_off`.
//
// Primary: a swing.  It cuts once, the first player the blade passes over; touching does nothing.
//   A cut from behind is a backstab and does heavy damage.
//   An energy shot (a bolt) that meets the blade during a swing goes back at whoever fired it.
// Alt-fire (+use): the blink lunge.  With an enemy near the crosshair the player passes through them
//   and comes out behind, turned to face their back, nicking them on the way: it is the way in for
//   the backstab, not the kill.  It has a wait, shown on the shared gauge; a saber kill
//   makes it ready at once.
// It runs once a server frame for a person (bots keep the stock Ion Ripper).
//
// Every number below is a draft to change after play.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define SABER_DAMAGE        35
#define SABER_BACKSTAB      90      // with the lunge's nick: 100, an unarmored player without the mega health
#define SABER_BACK_DOT      0.5f    // victim looking this much away from the attacker = cut from behind
#define SABER_REACH         150.0f  // how far the cut reaches from the eye
#define SABER_SWING_FRAMES  7       // server frames a swing takes: one slow sweep, not quick jabs
#define SABER_SWING_ARC     0.9f    // how far to each side of the crosshair the cut sweeps (tangent: ~42 degrees)
#define SABER_SWING_GAP     2       // frames between swings while fire is held
#define SABER_DEFLECT_R     90.0f   // an energy shot this near the blade during a swing is sent back
#define SABER_DEFLECT_TRUE  0.7f    // share of deflects that lead a moving shooter; the rest go where they stood
#define SABER_DEFLECT_OFF   24.0f   // and are up to this far off, in units
#define SABER_LUNGE_RANGE   300.0f
#define SABER_LUNGE_CONE    0.90f   // cosine of the angle off the crosshair (about 25 degrees)
#define SABER_LUNGE_PAST    48.0f   // how far behind the target the lunge ends
#define SABER_LUNGE_DAMAGE  10      // a nick: the lunge is for getting behind them, the backstab does the damage
#define SABER_LUNGE_DELAY   4.0f    // seconds between lunges
// Each blade colour leaves its own effect on a plain cut (never on a backstab or the lunge's nick).
#define SABER_STEAL_MAX     150     // red: stolen health may fill the player past 100, to this
#define SABER_STEAL         25      // red: health the cut gives the one with the blade, not at once:
#define SABER_STEAL_STEP    5       //   this much at a time,
#define SABER_STEAL_TICK    5       //   every so many server frames, each with the regeneration rune's heartbeat
enum { SABER_RED, SABER_GREEN, SABER_BLUE, SABER_YELLOW, SABER_ORANGE };   // as saber_colours

// The blade takes a new colour every life (Billy, 2026-12-12).  Five of them: white was tried and
// dropped, no effect fitted it.  Quake 2's own laser colours, by palette.
static const int saber_colours[] = {
    (int)0xf2f2f0f0,    // red
    (int)0xd0d1d2d3,    // green
    (int)0xf3f3f1f1,    // blue
    (int)0xdcdddedf,    // yellow
    (int)0xe0e1e2e3,    // orange
};
static const char *const saber_models[] = {     // same order
    "models/weapons/v_arsaber/red.md2", "models/weapons/v_arsaber/green.md2", "models/weapons/v_arsaber/blue.md2",
    "models/weapons/v_arsaber/yellow.md2", "models/weapons/v_arsaber/orange.md2",
};
// Sounds.  Billy's test server uses the saber sounds of his own copy of Star Wars Quake, from a pack
// on his client only; they are not ours to ship (their readme forbids passing parts on), so they are
// in no repository and not on the server.  SABER_OWN_SOUNDS 0 = stock Quake 2 sounds stand in.
#define SABER_OWN_SOUNDS 1
#if SABER_OWN_SOUNDS
#define SABER_SND_ON        "weapons/sabre/on.wav"
#define SABER_SND_OFF       "weapons/sabre/off.wav"
#define SABER_SND_HUM       "weapons/sabre/idle.wav"
#define SABER_SND_STRIKE1   "weapons/sabre/strike1.wav"
#define SABER_SND_STRIKE2   "weapons/sabre/strike2.wav"
static const char *const saber_swing_snd[4] = {
    "weapons/sabre/swing1.wav", "weapons/sabre/swing2.wav", "weapons/sabre/swing3.wav", "weapons/sabre/swing4.wav",
};
#else
#define SABER_SND_ON        "weapons/noammo.wav"
#define SABER_SND_OFF       "weapons/noammo.wav"
#define SABER_SND_HUM       "weapons/rg_hum.wav"
#define SABER_SND_STRIKE1   "weapons/lashit.wav"
#define SABER_SND_STRIKE2   "misc/fhit3.wav"
static const char *const saber_swing_snd[4] = { "misc/lasfly.wav", "misc/lasfly.wav", "misc/lasfly.wav", "misc/lasfly.wav" };
#endif

#define SABER_VIEWMODEL 0       // 1 = the blade is the view model (unseen with cl_gun 0), 0 = beams
#define SABER_BEAM_SCALE 1.2f   // the beam blade is the model's pose, this much bigger and further out: just outside the body
#define SABER_FWD       13.0f   // how far ahead of the eye the hand is held (20 looked too far off when standing still)
#define SABER_LEAD      0.13f   // seconds the blade is placed ahead along the player's velocity, plus their ping
#define SABER_BLADE_LEN 27.0f   // as mksaber.py's BLADE_LEN
#define SABER_BEAMS     3
#define SABER_COLOURS   ((int)(sizeof(saber_colours) / sizeof(saber_colours[0])))

typedef struct {
    edict_t *beam[SABER_BEAMS];     // core, glow, trail
    edict_t *cut;           // who this swing has already cut
    int     swing_start;    // framenum, 0 = not swinging
    int     swing_next;
    int     swings;         // counts them, so they alternate
    int     lunge_next;
    int     streak_until;   // the blade is drawn as the lunge's path up to this frame
    vec3_t  streak_from;
    int     colour;         // index into saber_colours, picked each life
    int     steal;          // red: health still owed to the player
    int     steal_next;
    int     swing_end;      // framenum the last swing ended
    int     stock_frame;    // the stand-in's own gun frame, while ours is shown
    bool    has_stock;
    bool    attack;         // fire was wanted since the last frame
    bool    use_down;
    bool    in_hand;
} ars_saber_t;

static ars_saber_t ars_saber[MAX_CLIENTS];

static ars_saber_t *ARS_Saber(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_saber[c] : NULL;
}

static bool ARS_SaberOwns(edict_t *ent)
{
    return ARS_GunOn("saber") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_SaberInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_SaberOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Ionripper") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// Each weapon think of the stand-in, before it looks at the fire button: the press is kept for the
// saber and taken from the Ion Ripper, which therefore never fires and never asks for cells.
void ARS_SaberThink(edict_t *ent)
{
    ars_saber_t *s = ARS_Saber(ent);
    gclient_t *cl = ent->client;

    if (!s || !ARS_SaberOwns(ent))
        return;
    if (s->has_stock) {     // the stand-in's weapon code goes on from its own frame, not the saber's
        cl->ps.gunframe = s->stock_frame;
        s->has_stock = false;
    }
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        s->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

// ars_walljump.c: the wall jump is the saber's for now.
bool ARS_SaberHolding(edict_t *ent)
{
    return ARS_SaberInHand(ent);
}

static bool ARS_SaberIsBeam(edict_t *ent, edict_t *b)
{
    return b && b->inuse && b->owner == ent && b->classname && !strcmp(b->classname, "ars_saber");
}

static edict_t *ARS_SaberBeam(edict_t *ent, ars_saber_t *s, int i)
{
    edict_t *b = s->beam[i];

    if (ARS_SaberIsBeam(ent, b))
        return b;       // a map change or a reused slot leaves a stale pointer: checked, never trusted
    b = G_Spawn();
    b->classname = "ars_saber";
    b->owner = ent;
    b->movetype = MOVETYPE_NONE;
    b->solid = SOLID_NOT;
    b->s.modelindex = 1;    // a beam needs any model to be sent
    b->s.renderfx = RF_BEAM | RF_TRANSLUCENT;
    b->s.frame = i ? 2 : 1; // width: thin, the blade is close to the eye
    VectorSet(b->mins, -8, -8, -8);
    VectorSet(b->maxs, 8, 8, 8);
    s->beam[i] = b;
    return b;
}

static void ARS_SaberHide(edict_t *ent, ars_saber_t *s)
{
    int i;

    for (i = 0; i < SABER_BEAMS; i++)
        if (ARS_SaberIsBeam(ent, s->beam[i]) && !(s->beam[i]->svflags & SVF_NOCLIENT)) {
            s->beam[i]->svflags |= SVF_NOCLIENT;
            gi.linkentity(s->beam[i]);
        }
}

// One of the blade's beams, from..to; NULL = not shown.
static void ARS_SaberDraw(edict_t *ent, ars_saber_t *s, int i, vec3_t from, vec3_t to)
{
    edict_t *b;

    if (!from) {
        if (ARS_SaberIsBeam(ent, s->beam[i]) && !(s->beam[i]->svflags & SVF_NOCLIENT)) {
            s->beam[i]->svflags |= SVF_NOCLIENT;
            gi.linkentity(s->beam[i]);
        }
        return;
    }
    b = ARS_SaberBeam(ent, s, i);
    b->svflags &= ~SVF_NOCLIENT;
    b->s.skinnum = saber_colours[s->colour % SABER_COLOURS];
    VectorCopy(from, b->s.origin);
    VectorCopy(to, b->s.old_origin);
    gi.linkentity(b);
}

static void ARS_SaberSparks(vec3_t pos, vec3_t dir)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPARKS);    // read by the client as a position and a direction
    gi.WritePosition(pos);
    gi.WriteDir(dir);
    gi.multicast(pos, MULTICAST_PVS);
}

// What the blade's colour does to a player it cuts.  Each one shows: on the victim for everyone
// (ars_status.c's shells and particles, or the throw itself), and for the one with the blade.
static void ARS_SaberColourHit(edict_t *ent, ars_saber_t *s, edict_t *victim, vec3_t point)
{
    int i;

    switch (s->colour % SABER_COLOURS) {
    case SABER_ORANGE:
        ARS_Afflict(victim, ent, ARS_FIRE);
        break;
    case SABER_BLUE:
        ARS_Afflict(victim, ent, ARS_COLD);
        break;
    case SABER_YELLOW:
        ARS_Afflict(victim, ent, ARS_SHOCK);
        break;
    case SABER_GREEN:
        ARS_Afflict(victim, ent, ARS_POISON);
        break;
    case SABER_RED:     // lifesteal: blood leaves them, health comes to the blade's owner
        for (i = 0; i < 3; i++) {
            gi.WriteByte(svc_temp_entity);
            gi.WriteByte(TE_MOREBLOOD);     // read as a position and a direction
            gi.WritePosition(point);
            gi.WriteDir(vec3_origin);
            gi.multicast(point, MULTICAST_PVS);
        }
        s->steal += SABER_STEAL;    // paid out a little at a time, in ARS_SaberFrame
        if (s->steal > 2 * SABER_STEAL)
            s->steal = 2 * SABER_STEAL;
        break;
    }
}

// One cut.  A kill makes the lunge ready again.
static void ARS_SaberCut(edict_t *ent, ars_saber_t *s, edict_t *victim, vec3_t dir, vec3_t point, int damage)
{
    vec3_t vf, flat;
    bool back = false;

    if (victim->client && damage == SABER_DAMAGE) {
        AngleVectors(victim->client->v_angle, vf, NULL, NULL);
        vf[2] = 0;
        VectorNormalize(vf);
        VectorSubtract(victim->s.origin, ent->s.origin, flat);
        flat[2] = 0;
        VectorNormalize(flat);
        back = DotProduct(vf, flat) > SABER_BACK_DOT;   // they face away from the one with the blade
    }
    if (back)
        damage = SABER_BACKSTAB;
    gi.sound(ent, CHAN_WEAPON, gi.soundindex(back ? SABER_SND_STRIKE2 : SABER_SND_STRIKE1), 1, ATTN_NORM, 0);
    T_Damage(victim, ent, ent, dir, point, vec3_origin, damage, back ? 300 : 120, 0, MOD_CHAINFIST);
    if (victim->client && !back && damage == SABER_DAMAGE && victim->health > 0)
        ARS_SaberColourHit(ent, s, victim, point);
    if (victim->client && victim->health < 1)
        s->lunge_next = 0;
}

// During a swing: energy shots near the blade and ahead of the player go back toward whoever fired
// them, as the saber's own.  Bolts only -- rockets and grenades are the chainsaw's to deflect.
static void ARS_SaberDeflect(edict_t *ent, vec3_t eye, vec3_t forward)
{
    vec3_t blade, d, back;
    edict_t *e, *from;
    float speed;
    int i, j;

    VectorMA(eye, 48, forward, blade);
    for (i = game.maxclients + 1, e = g_edicts + i; i < globals.num_edicts; i++, e++) {
        if (!e->inuse || e->client || e->owner == ent || !e->touch || e->movetype != MOVETYPE_FLYMISSILE)
            continue;
        if (!e->classname || (strcmp(e->classname, "bolt") && strcmp(e->classname, "shockbolt") &&
                              strcmp(e->classname, "tracker")))
            continue;   // not an energy shot
        VectorSubtract(e->s.origin, blade, d);
        if (VectorLength(d) > SABER_DEFLECT_R)
            continue;
        VectorSubtract(e->s.origin, eye, d);
        if (DotProduct(d, forward) < 0)
            continue;   // behind the player
        from = e->owner;
        speed = VectorLength(e->velocity);
        if (speed < 300)
            speed = 300;
        if (from && from->inuse && from != ent) {
            VectorSubtract(from->s.origin, e->s.origin, back);
            back[2] += from->viewheight * 0.5f;
            if (random() < SABER_DEFLECT_TRUE)      // a true return: aimed at where they will be
                VectorMA(back, VectorLength(back) / speed, from->velocity, back);
            else                                    // a loose one: at where they stood, and a little off
                for (j = 0; j < 3; j++)
                    back[j] += crandom() * SABER_DEFLECT_OFF;
        } else {
            VectorNegate(e->velocity, back);
        }
        VectorNormalize(back);
        VectorScale(back, speed, e->velocity);
        vectoangles(back, e->s.angles);
        e->owner = ent;
        gi.linkentity(e);
        ARS_SaberSparks(e->s.origin, back);
        gi.sound(ent, CHAN_ITEM, gi.soundindex(SABER_SND_STRIKE1), 1, ATTN_NORM, 0);
    }
}

// The enemy nearest the crosshair, in range and in sight.
static edict_t *ARS_SaberLungeTarget(edict_t *ent, vec3_t start, vec3_t forward)
{
    edict_t *e, *best = NULL;
    vec3_t centre, dir;
    float dist, dot, bestdot = SABER_LUNGE_CONE;
    trace_t tr;
    int i;

    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (!e->inuse || e == ent || !e->client || e->health < 1 || e->deadflag || !e->solid || !e->takedamage)
            continue;
        VectorMA(e->s.origin, 0.5f, e->mins, centre);
        VectorMA(centre, 0.5f, e->maxs, centre);
        VectorSubtract(centre, start, dir);
        dist = VectorNormalize(dir);
        if (dist > SABER_LUNGE_RANGE)
            continue;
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

// The blink: through the target to a free spot behind them.  False = nowhere to come out.
static bool ARS_SaberLunge(edict_t *ent, ars_saber_t *s, edict_t *target)
{
    vec3_t dir, dest, from, face;
    trace_t tr;
    float d;
    int i;

    VectorSubtract(target->s.origin, ent->s.origin, dir);
    dir[2] = 0;
    if (VectorNormalize(dir) < 1)
        return false;
    VectorMA(target->s.origin, SABER_LUNGE_PAST, dir, dest);
    tr = gi.trace(target->s.origin, ent->mins, ent->maxs, dest, target, MASK_PLAYERSOLID);
    if (tr.startsolid || tr.allsolid)
        return false;
    VectorCopy(tr.endpos, dest);
    VectorSubtract(dest, target->s.origin, from);
    d = VectorLength(from);
    if (d < 34)
        return false;   // a wall right behind them: the two boxes would overlap
    tr = gi.trace(dest, ent->mins, ent->maxs, dest, ent, MASK_PLAYERSOLID);
    if (tr.startsolid || tr.allsolid)
        return false;   // someone, or something, is standing there

    VectorCopy(ent->s.origin, s->streak_from);
    s->streak_from[2] += ent->viewheight - 20;
    s->streak_until = level.framenum + 2;

    gi.unlinkentity(ent);
    VectorCopy(dest, ent->s.origin);
    VectorCopy(dest, ent->s.old_origin);
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.origin[i] = COORD2SHORT(ent->s.origin[i]);
    ent->groundentity = NULL;
    ent->s.event = EV_PLAYER_TELEPORT;  // no sliding between the two spots on the clients
    gi.linkentity(ent);

    // turned around, looking at their back
    VectorNegate(dir, from);
    vectoangles(from, face);
    face[PITCH] = face[ROLL] = 0;
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(face[i] - ent->client->resp.cmd_angles[i]);
    VectorCopy(face, ent->s.angles);
    VectorCopy(face, ent->client->ps.viewangles);
    VectorCopy(face, ent->client->v_angle);

    ARS_SaberCut(ent, s, target, dir, target->s.origin, SABER_LUNGE_DAMAGE);
    return true;
}

// Once a server frame for each person.
void ARS_SaberFrame(edict_t *ent)
{
    ars_saber_t *s = ARS_Saber(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye, hilt, dir, tip, end, cutdir, ahead;
    vec3_t mins = { -6, -6, -6 }, maxs = { 6, 6, 6 };
    trace_t tr;
    edict_t *target;
    bool use, pressed, attack, was;
    float side, k, phi, hr, hz, lean, fwd, t;
    int n;

    if (!s)
        return;
    cl = ent->client;
    use = (cl->buttons & BUTTON_USE) != 0;
    pressed = (use && !s->use_down) || (!use && !s->use_down && (cl->latched_buttons & BUTTON_USE));
    s->use_down = use;
    attack = s->attack;
    s->attack = false;
    if (s->steal > 0 && ent->health > 0 && !ent->deadflag) {    // red's stolen health trickles in
        if (level.framenum >= s->steal_next) {
            n = min(s->steal, SABER_STEAL_STEP);
            s->steal -= n;
            s->steal_next = level.framenum + SABER_STEAL_TICK;
            if (ent->health < SABER_STEAL_MAX)     // past full health, up to this: it stays, it does not drain away
                ent->health = min(ent->health + n, SABER_STEAL_MAX);
            cl->bonus_alpha = 0.15f;    // the pickup flash, faint
            gi.sound(ent, CHAN_AUTO, gi.soundindex("ctf/tech4.wav"), 1, ATTN_NORM, 0);    // the regeneration rune's heartbeat
        }
    } else {
        s->steal = 0;
    }
    was = s->in_hand;
    s->in_hand = !level.intermission_framenum && ARS_SaberInHand(ent);

    if (!s->in_hand) {
        if (was) {
            if (ent->health > 0)
                gi.sound(ent, CHAN_WEAPON, gi.soundindex(SABER_SND_OFF), 1, ATTN_NORM, 0);
            cl->weapon_sound = 0;
            s->swing_start = 0;
        }
        s->has_stock = false;
        ARS_SaberHide(ent, s);
        return;
    }
    s->stock_frame = cl->ps.gunframe;
    s->has_stock = true;
    // SABER_VIEWMODEL: tools/arsenal/mksaber.py's model, one per colour, frame 0 at rest, 1..7 and 8..14 the swings
    cl->ps.gunindex = SABER_VIEWMODEL ? gi.modelindex(saber_models[s->colour % SABER_COLOURS]) : 0;
    cl->ps.gunframe = 0;
    if (!was)
        gi.sound(ent, CHAN_WEAPON, gi.soundindex(SABER_SND_ON), 1, ATTN_NORM, 0);
    cl->weapon_sound = gi.soundindex(SABER_SND_HUM);

    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;

    // alt-fire: the blink lunge
    if (pressed) {
        if (level.framenum >= s->lunge_next && (target = ARS_SaberLungeTarget(ent, eye, forward)) != NULL &&
            ARS_SaberLunge(ent, s, target)) {
            s->lunge_next = target->health < 1 ? 0 : level.framenum + (int)(SABER_LUNGE_DELAY * BASE_FRAMERATE);
            VectorCopy(ent->s.origin, eye);
            eye[2] += ent->viewheight;
            AngleVectors(cl->v_angle, forward, right, up);  // the lunge turned the player around
        } else {
            gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        }
    }

    // primary: start a swing
    if (attack && !s->swing_start && level.framenum >= s->swing_next) {
        s->swing_start = level.framenum;
        if (level.framenum - s->swing_end > SABER_SWING_GAP + 2)
            s->swings = 0;      // from rest a swing starts at the right; chained swings alternate
        s->swings++;
        s->cut = NULL;
        gi.sound(ent, CHAN_WEAPON, gi.soundindex(saber_swing_snd[Q_rand() % 4]), 1, ATTN_NORM, 0);
        PlayerNoise(ent, eye, PNOISE_WEAPON);
    }

    // Where the blade is this frame.  It is held up in front of the player and swung in the plane of
    // the screen, the way a sword is: at rest it stands at the right of the view; a swing carries it
    // from one side over the top and down the other while the hand crosses the view, and leans it
    // out toward the enemy in the middle.  Every other swing goes the other way.
    n = s->swing_start ? level.framenum - s->swing_start : -1;
    if (n >= SABER_SWING_FRAMES) {
        s->swing_start = 0;
        s->swing_next = level.framenum + SABER_SWING_GAP;
        s->swing_end = level.framenum;
        n = -1;
    }
    // the same poses as the view model's frames (mksaber.py), twice the size and twice as far out
    if (n < 0) {
        phi = -14;
        hr = 9;
        hz = -10;
        lean = 0.30f;
        fwd = SABER_FWD;
        VectorCopy(forward, cutdir);
    } else {
        side = (s->swings & 1) ? 1.0f : -1.0f;
        t = (float)n / (SABER_SWING_FRAMES - 1);
        t = t * t * (3 - 2 * t);    // eased: slow wind-up, fast middle, follow-through
        cl->ps.gunframe = (side > 0 ? 1 : 1 + SABER_SWING_FRAMES) + n;
        phi = side * (-55 + 160 * t);       // from tilted back on one side to pointing down and out on the other
        hr = side * (12 - 21 * t);          // the hand crosses the view
        hz = -9 + 3.5f * sinf(M_PI * t) - 1.5f * t;
        lean = 0.20f + 0.70f * sinf(M_PI * t);  // leans out toward the enemy in the middle
        fwd = SABER_FWD + 3 * sinf(M_PI * t);
        k = side * SABER_SWING_ARC * (1 - 2 * t);   // the cut follows the blade across the crosshair
        VectorMA(forward, k, right, cutdir);
        VectorMA(cutdir, -0.3f * k, up, cutdir);
        VectorNormalize(cutdir);
        ARS_SaberDeflect(ent, eye, forward);
    }
    // A beam is drawn where the server last had it, and the player's own view runs ahead of that
    // (their client predicts their movement), so a running player would leave the blade behind.
    // It is put where the eye will be by the time it is drawn.
    // (not while their client does not predict -- a slide: then the view is the server's position too)
    VectorMA(eye, (cl->ps.pmove.pm_flags & PMF_NO_PREDICTION) ? 0 : SABER_LEAD + cl->ping * 0.001f, ent->velocity, ahead);
    VectorMA(ahead, fwd * SABER_BEAM_SCALE, forward, hilt);
    VectorMA(hilt, hr * SABER_BEAM_SCALE, right, hilt);
    VectorMA(hilt, hz * SABER_BEAM_SCALE, up, hilt);
    phi *= M_PI / 180;      // measured from straight up, toward the left
    VectorScale(up, cosf(phi), dir);
    VectorMA(dir, -sinf(phi), right, dir);
    VectorMA(dir, lean, forward, dir);
    VectorNormalize(dir);
    VectorMA(hilt, SABER_BLADE_LEN * SABER_BEAM_SCALE, dir, tip);
    tr = gi.trace(eye, NULL, NULL, hilt, ent, MASK_SOLID);
    VectorCopy(tr.endpos, hilt);    // against a wall the hand comes back with the player
    tr = gi.trace(hilt, NULL, NULL, tip, ent, MASK_SOLID);
    VectorCopy(tr.endpos, tip);     // the blade stops at a wall
    if (tr.fraction < 1 && n >= 0)
        ARS_SaberSparks(tr.endpos, tr.plane.normal);

    // the cut: from the eye, sweeping across the crosshair with the blade
    if (n >= 0 && !s->cut) {
        VectorMA(eye, SABER_REACH, cutdir, end);
        tr = gi.trace(eye, mins, maxs, end, ent, MASK_SHOT);
        if (tr.fraction < 1 && tr.ent && tr.ent != world && tr.ent->takedamage) {
            s->cut = tr.ent;
            ARS_SaberCut(ent, s, tr.ent, cutdir, tr.endpos, SABER_DAMAGE);
        }
    }

    // Drawn as one blade of two beams, core inside glow.  The client moves a beam smoothly between
    // server frames, so the swing needs no trail.  A beam is seen whatever the player's cl_gun is,
    // which a view model is not (Billy plays without gun models).
    if (level.framenum < s->streak_until) {     // the lunge's path, for a moment
        ARS_SaberDraw(ent, s, 0, s->streak_from, hilt);
        ARS_SaberDraw(ent, s, 1, s->streak_from, hilt);
    } else if (SABER_VIEWMODEL) {
        ARS_SaberHide(ent, s);
    } else {
        ARS_SaberDraw(ent, s, 0, hilt, tip);
        ARS_SaberDraw(ent, s, 1, hilt, tip);
    }
    ARS_SaberDraw(ent, s, 2, NULL, NULL);
}

// g_spawn.c, at each map's start: the view models are named before anyone connects, because a
// client fetches only the models it is told of while it loads the map.
void ARS_SaberPrecache(void)
{
    int i;

    if (SABER_VIEWMODEL && ARS_Enabled() && ARS_GunOn("saber"))
        for (i = 0; i < SABER_COLOURS; i++)
            gi.dprintf("arsenal: %s is model %d\n", saber_models[i], gi.modelindex(saber_models[i]));
}

// p_client.c, through ARS_Spawn: a new life, a new colour (never the one just used).
void ARS_SaberSpawn(edict_t *ent)
{
    ars_saber_t *s = ARS_Saber(ent);

    if (s)
        s->steal = 0;
    if (s)
        s->colour = (s->colour + 1 + (int)(random() * (SABER_COLOURS - 1))) % SABER_COLOURS;
}

// `sabercolor red|green|blue|yellow|orange`: the blade's colour now, for trying the effects.
bool ARS_SaberCommand(edict_t *ent, const char *cmd)
{
    static const char *const names[] = { "red", "green", "blue", "yellow", "orange" };
    ars_saber_t *s = ARS_Saber(ent);
    int i;

    if (Q_stricmp(cmd, "sabercolor"))
        return false;
    for (i = 0; s && i < SABER_COLOURS; i++)
        if (!Q_stricmp(gi.argv(1), names[i])) {
            s->colour = i;
            gi.cprintf(ent, PRINT_HIGH, "saber: %s\n", names[i]);
            return true;
        }
    gi.cprintf(ent, PRINT_HIGH, "sabercolor red|green|blue|yellow|orange\n");
    return true;
}

// The shared gauge: the lunge coming back.
int ARS_SaberGauge(edict_t *ent, const char **label)
{
    ars_saber_t *s = ARS_Saber(ent);
    float left;

    if (!s || !s->in_hand || level.framenum >= s->lunge_next)
        return -1;
    left = (s->lunge_next - level.framenum) / (SABER_LUNGE_DELAY * BASE_FRAMERATE);
    *label = "LUNGE";
    return left >= 1 ? 0 : (int)((1 - left) * 10);
}

void ARS_SaberClear(edict_t *ent)
{
    ars_saber_t *s = ARS_Saber(ent);
    int i;

    if (!s)
        return;
    for (i = 0; i < SABER_BEAMS; i++)
        if (ARS_SaberIsBeam(ent, s->beam[i]))
            G_FreeEdict(s->beam[i]);
    memset(s, 0, sizeof(*s));
}
