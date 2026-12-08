/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/ig/ig_chase.c -- IG-80 `ig_chasemodes 1`: more chase cameras for the
// rulesets without OSP's (CTF above all; Billy, 2026-12-08: his OSP mod had
// several viewpoints and LMCTF's observers had a smooth movie-like chase and a
// camera looking backwards from the player -- fun to watch defenders chasing a
// flag thief).  Written for this tree; nothing taken from LMCTF (no licence).
//
// `chasemode` cycles a chasing spectator's camera (or `chasemode <name>`):
//   Smooth             further back and higher, gliding after the player (a
//                      third of the way each frame) and looking just ahead of it
//   Over-the-shoulder  close, to the right of the head, along the player's view
//   In-eyes            the player's own view (12 units in front of the eyes, as
//                      OSP's in-eyes, so the player's own model stays out of it)
//   Butt-cam           at the player's back, looking backwards
//   Classic            upstream's camera, 30 units behind the eyes (last)
// The CTF menu's chase row names the mode while chasing; selecting it goes to
// the next one, and after Classic it leaves the chase camera as before.
// Look-around (as OSP's chase): the mouse orbits the camera round the player
// (all but In-eyes), forward and back zoom in and out.  A new mode starts
// centred.  Classic with no look-around is upstream's own code untouched.
// 0 (default): upstream.  OSP Tourney keeps its own chase camera.

#include "g_local.h"
#include "ig/ig.h"

// the cycle's order, upstream's camera last (Billy, 2026-12-08); a new chase starts Smooth
enum { IGCAM_SMOOTH, IGCAM_SHOULDER, IGCAM_EYES, IGCAM_BUTT, IGCAM_CLASSIC, IGCAM_N };
static const char *const igcam_names[IGCAM_N] = { "Smooth", "Over-the-shoulder", "In-eyes", "Butt-cam", "Classic" };
static const char *const igcam_keys[IGCAM_N] = { "smooth", "shoulder", "eyes", "butt", "classic" };
static const char *const igcam_rows[IGCAM_N] = { "Chase Camera: Smooth", "Chase Camera: Shoulder", "Chase Camera: In-eyes",
                                                 "Chase Camera: Butt-cam", "Chase Camera: Classic" };

static struct {
    int     mode;
    float   yaw, pitch, zoom;   // look-around
    vec3_t  last;               // the client's own angles last command (the mouse's movement)
    bool    lastset;
    vec3_t  pos;                // where the camera was (the smooth glide)
    const edict_t *posfor;
    int     posframe;
} igcam[MAX_CLIENTS];

static bool IG_ChaseModesOn(void)
{
    return gi.cvar("ig_chasemodes", "0", 0)->integer != 0 && !G_IsOspRuleset();
}

static int IG_CamClient(const edict_t *ent)
{
    int c = (int)(ent - g_edicts) - 1;

    return c >= 0 && c < MAX_CLIENTS ? c : -1;
}

static float IG_CamWrap(float a)
{
    while (a > 180)
        a -= 360;
    while (a < -180)
        a += 360;
    return a;
}

// a camera spot on the way from `from` to `want`, kept 4 units off walls
static void IG_CamTrace(edict_t *targ, const vec3_t from, const vec3_t want, vec3_t out)
{
    vec3_t mins = { -4, -4, -4 }, maxs = { 4, 4, 4 };
    trace_t tr = gi.trace(from, mins, maxs, want, targ, MASK_SOLID);

    VectorCopy(tr.endpos, out);
}

// ClientThink, chasing: the mouse orbits, forward and back zoom
void IG_ChaseControls(edict_t *ent, const usercmd_t *ucmd)
{
    int c = IG_CamClient(ent), i;
    vec3_t a;

    if (c < 0 || !IG_ChaseModesOn() || !ent->client->chase_target)
        return;
    for (i = 0; i < 3; i++)
        a[i] = SHORT2ANGLE(ucmd->angles[i]);
    if (igcam[c].lastset && igcam[c].mode != IGCAM_EYES) {
        igcam[c].yaw = IG_CamWrap(igcam[c].yaw + IG_CamWrap(a[YAW] - igcam[c].last[YAW]));
        igcam[c].pitch = Q_clipf(igcam[c].pitch + IG_CamWrap(a[PITCH] - igcam[c].last[PITCH]), -80, 80);
    }
    VectorCopy(a, igcam[c].last);
    igcam[c].lastset = true;
    if (ucmd->forwardmove < 0)
        igcam[c].zoom = min(igcam[c].zoom + ucmd->msec * 0.3f, 300);
    else if (ucmd->forwardmove > 0)
        igcam[c].zoom = max(igcam[c].zoom - ucmd->msec * 0.3f, -20);
}

// UpdateChaseCam: true when this placed the camera (the chase line is still sent there)
bool IG_ChaseCam(edict_t *ent, edict_t *targ)
{
    int c = IG_CamClient(ent), i, mode;
    vec3_t eye, ang, fwd, right, want, pos, view, look, flat;
    float z;

    if (c < 0 || !IG_ChaseModesOn() || !targ->client || targ->deadflag)
        return false;   // (the death view: upstream's)
    mode = igcam[c].mode;
    z = igcam[c].zoom;
    if (mode == IGCAM_CLASSIC && !igcam[c].yaw && !igcam[c].pitch && !z)
        return false;
    VectorCopy(targ->s.origin, eye);
    eye[2] += targ->viewheight;
    VectorCopy(targ->client->v_angle, ang);
    if (mode != IGCAM_EYES) {
        ang[YAW] += igcam[c].yaw;
        ang[PITCH] = Q_clipf(ang[PITCH] + igcam[c].pitch, -80, 80);
    }
    switch (mode) {
    case IGCAM_EYES:
        AngleVectors(ang, fwd, NULL, NULL);
        VectorMA(eye, 12, fwd, want);
        IG_CamTrace(targ, eye, want, pos);
        VectorCopy(ang, view);
        break;
    case IGCAM_BUTT:
        VectorSet(flat, 0, ang[YAW], 0);
        AngleVectors(flat, fwd, NULL, NULL);
        VectorCopy(targ->s.origin, want);
        want[2] += 4;
        VectorMA(want, -(20 + z), fwd, want);
        IG_CamTrace(targ, targ->s.origin, want, pos);
        VectorSet(view, Q_clipf(5 + igcam[c].pitch, -80, 80), ang[YAW] + 180, 0);
        break;
    case IGCAM_SHOULDER:
        AngleVectors(ang, fwd, right, NULL);
        VectorMA(eye, -(48 + z), fwd, want);
        VectorMA(want, 18, right, want);
        want[2] += 6;
        IG_CamTrace(targ, eye, want, pos);
        VectorCopy(ang, view);
        break;
    case IGCAM_SMOOTH:
        VectorSet(flat, Q_clipf(ang[PITCH] * 0.5f, -30, 45), ang[YAW], 0);
        AngleVectors(flat, fwd, NULL, NULL);
        VectorMA(eye, -(110 + z), fwd, want);
        want[2] += 24;
        IG_CamTrace(targ, eye, want, want);
        if (igcam[c].posfor == targ && level.framenum - igcam[c].posframe <= 2 &&
            Distance(igcam[c].pos, want) < 600) {
            for (i = 0; i < 3; i++)
                want[i] = igcam[c].pos[i] + (want[i] - igcam[c].pos[i]) / 3;
        }
        IG_CamTrace(targ, eye, want, pos);   // (the glide never puts a wall between them)
        VectorSet(flat, 0, ang[YAW], 0);
        AngleVectors(flat, fwd, NULL, NULL);
        VectorMA(eye, 48, fwd, look);
        VectorSubtract(look, pos, look);
        vectoangles(look, view);
        if (view[PITCH] > 180)
            view[PITCH] -= 360;
        break;
    default:   // Classic with look-around: upstream's placement, turned
        if (ang[PITCH] > 56)
            ang[PITCH] = 56;
        AngleVectors(ang, fwd, NULL, NULL);
        VectorMA(eye, -(30 + z), fwd, want);
        if (want[2] < targ->s.origin[2] + 20)
            want[2] = targ->s.origin[2] + 20;
        if (!targ->groundentity)
            want[2] += 16;
        IG_CamTrace(targ, eye, want, pos);
        VectorCopy(ang, view);
        break;
    }
    VectorCopy(pos, igcam[c].pos);
    igcam[c].posfor = targ;
    igcam[c].posframe = level.framenum;

    ent->client->ps.pmove.pm_type = PM_FREEZE;
    VectorCopy(pos, ent->s.origin);
    for (i = 0; i < 3; i++)
        ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT(view[i] - ent->client->resp.cmd_angles[i]);
    view[ROLL] = 0;
    VectorCopy(view, ent->client->ps.viewangles);
    VectorCopy(view, ent->client->v_angle);
    ent->viewheight = 0;
    ent->client->ps.pmove.pm_flags |= PMF_NO_PREDICTION;
    gi.linkentity(ent);
    return true;
}

static void IG_ChaseSetMode(edict_t *ent, int c, int mode)
{
    igcam[c].mode = mode;
    igcam[c].yaw = igcam[c].pitch = igcam[c].zoom = 0;
    igcam[c].posfor = NULL;
    gi.centerprintf(ent, "Chase camera: %s%s", igcam_names[mode],
                    mode == IGCAM_EYES ? "" : "\nmouse looks around, forward/back zoom");
}

// the CTF menu's chase row while chasing: the mode it is in (NULL: upstream's "Leave Chase Camera")
const char *IG_ChaseMenuRow(const edict_t *ent)
{
    int c = IG_CamClient(ent);

    return c >= 0 && IG_ChaseModesOn() ? igcam_rows[igcam[c].mode] : NULL;
}

// the chase row selected while chasing: the next mode; after Classic (the last) false, and the chase is left
bool IG_ChaseMenuNext(edict_t *ent)
{
    int c = IG_CamClient(ent);

    if (c < 0 || !IG_ChaseModesOn())
        return false;
    if (igcam[c].mode == IGCAM_N - 1) {
        igcam[c].mode = 0;   // (the next chase starts at the top)
        return false;
    }
    IG_ChaseSetMode(ent, c, igcam[c].mode + 1);
    return true;
}

// `chasemode` [smooth|shoulder|eyes|butt|classic]: no argument, the next one (round the cycle)
bool IG_ChaseModeCommand(edict_t *ent, const char *cmd)
{
    int c = IG_CamClient(ent), i, mode;
    const char *a;

    if (Q_stricmp(cmd, "chasemode"))
        return false;
    if (c < 0)
        return true;
    if (!IG_ChaseModesOn()) {
        gi.cprintf(ent, PRINT_HIGH, "Chase camera modes are off on this server.\n");
        return true;
    }
    mode = (igcam[c].mode + 1) % IGCAM_N;
    a = gi.argc() > 1 ? gi.argv(1) : "";
    if (*a) {
        for (i = 0; i < IGCAM_N && Q_stricmp(a, igcam_keys[i]); i++)
            ;
        if (i == IGCAM_N) {
            gi.cprintf(ent, PRINT_HIGH, "chasemode: classic, smooth, shoulder, eyes or butt (no argument: the next one)\n");
            return true;
        }
        mode = i;
    }
    IG_ChaseSetMode(ent, c, mode);
    return true;
}
