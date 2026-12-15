// ars_walljump.c -- the wall jump (arsenal).
//
// In the air beside a wall, a fresh press of jump kicks the player up and ALONG it, the way they
// look, as a run up and across the wall.  For now it belongs to the saber: only a person with
// the saber in hand can do it (arsenal_walljump 1).  It is also meant to become a rune that grants
// it with any gun; value 2 gives it to everybody and stands in for that until runes exist.
//
// It is one push applied by the game just before a move command's pmove.  A client predicts its own
// movement and does not know about the push, so the kicker's screen is corrected once at the kick;
// after that the flight is ordinary air movement and predicts as usual.
//
// All numbers are drafts.

#include "../g_local.h"
#include "arsenal.h"

#define WJ_REACH    14.0f   // how near the wall must be, from the side of the body
#define WJ_PUSH     320.0f  // speed along the wall after a kick, at least
#define WJ_ADD      60.0f   // added to a speed along the wall that was already higher
#define WJ_TOP      600.0f  // and never above this
#define WJ_OFF      40.0f   // a small push off the wall
#define WJ_FLOOR    24.0f   // the floor must be at least this far under the feet: no kicks in a hop up stairs
#define WJ_HIGH     24.0f   // the wall must also be there this far above the middle of the body: a stair riser is not a wall
#define WJ_AIRTIME  2       // server frames off the ground before a kick counts
#define WJ_WAIT     3       // server frames between kicks
#define WJ_MAX      3       // kicks before the feet must touch ground again
#define WJ_SOUND    "*jump1.wav"

typedef struct {
    bool    held;       // jump was down at the last command
    int     left;       // framenum they last stood on ground
    int     last;       // framenum of the last kick
    int     used;       // kicks since they last stood on ground
} ars_wj_t;

static ars_wj_t ars_wj[MAX_CLIENTS];
static cvar_t *wj_on, *wj_up;

// p_client.c ClientThink, just before the pmove of one move command.
void ARS_WallJump(edict_t *ent, pmove_t *pm)
{
    static const float dirs[8][2] = {
        { 1, 0 }, { 0.707f, 0.707f }, { 0, 1 }, { -0.707f, 0.707f },
        { -1, 0 }, { -0.707f, -0.707f }, { 0, -1 }, { 0.707f, -0.707f } };
    int c = ent - g_edicts - 1, i;
    ars_wj_t *w;
    bool press;
    trace_t tr, best;
    vec3_t end;
    float into;

    if (!ent->client || c < 0 || c >= MAX_CLIENTS)
        return;
    w = &ars_wj[c];
    if (!wj_on)
    {
        wj_on = gi.cvar("arsenal_walljump", "1", 0);    // 0 off, 1 with the saber in hand, 2 everybody
        wj_up = gi.cvar("arsenal_walljump_up", "400", 0);   // speed upward (a floor jump is 270)
    }
    press = pm->cmd.upmove >= 10 && !w->held;
    w->held = pm->cmd.upmove >= 10;
    if (ent->groundentity) {
        w->left = level.framenum;
        w->used = 0;
        return;
    }
    if (!press || !ARS_Enabled() || !wj_on->integer || (ent->flags & (FL_BOT | FL_BOTCLIENT)) ||
        ent->health <= 0 || ent->deadflag || pm->s.pm_type != PM_NORMAL || G_IsObserver(ent) ||
        ent->waterlevel >= 2 || level.intermission_framenum)
        return;
    if (wj_on->integer == 1 && !ARS_SaberHolding(ent))
        return;
    if (level.framenum - w->left < WJ_AIRTIME || level.framenum - w->last < WJ_WAIT || w->used >= WJ_MAX)
        return;

    // Not close over a floor: jumping again and again up stairs and ramps is ordinary Quake 2, and
    // those presses must stay plain jumps (the first version kicked off stair risers and side walls).
    VectorCopy(ent->s.origin, end);
    end[2] -= WJ_FLOOR;
    tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);
    if (tr.fraction < 1 || tr.startsolid)
        return;

    // the nearest wall around the body: a surface that stands upright, not the sky
    memset(&best, 0, sizeof(best));
    best.fraction = 1;
    for (i = 0; i < 8; i++) {
        VectorCopy(ent->s.origin, end);
        end[0] += dirs[i][0] * WJ_REACH;
        end[1] += dirs[i][1] * WJ_REACH;
        tr = gi.trace(ent->s.origin, ent->mins, ent->maxs, end, ent, MASK_PLAYERSOLID);
        if (tr.fraction >= best.fraction || tr.startsolid || fabsf(tr.plane.normal[2]) > 0.3f)
            continue;
        if (tr.surface && (tr.surface->flags & SURF_SKY))
            continue;
        if (tr.ent && tr.ent->client)
            continue;       // a wall, not somebody's back
        {   // and a wall up at the shoulders too, not a step or a low ledge
            vec3_t hi, hiend;
            trace_t up;

            VectorCopy(ent->s.origin, hi);
            hi[2] += WJ_HIGH;
            VectorCopy(hi, hiend);
            hiend[0] += dirs[i][0] * (WJ_REACH + 26);
            hiend[1] += dirs[i][1] * (WJ_REACH + 26);
            up = gi.trace(hi, NULL, NULL, hiend, ent, MASK_PLAYERSOLID);
            if (up.fraction >= 1)
                continue;
        }
        best = tr;
    }
    if (best.fraction >= 1)
        return;

    // Along the wall, not away from it (his call: a wall is a way up and onward, the first version
    // kicked straight off it).  The way along is the way they look, laid flat on the wall; looking
    // square at the wall, it is the way they were already moving along it.  What carried them into
    // the wall is dropped, and a small push off it keeps the body from scraping.
    {
        float nx = best.plane.normal[0], ny = best.plane.normal[1], tx = -ny, ty = nx, len, along, look;
        vec3_t fwd;

        len = sqrtf(nx * nx + ny * ny);
        if (len < 0.01f)
            return;
        nx /= len; ny /= len; tx /= len; ty /= len;
        AngleVectors(ent->client->v_angle, fwd, NULL, NULL);
        look = fwd[0] * tx + fwd[1] * ty;
        along = ent->velocity[0] * tx + ent->velocity[1] * ty;
        if (fabsf(look) < 0.2f)
            look = along;
        if (look < 0) {
            tx = -tx; ty = -ty; along = -along;
        }
        along = along < WJ_PUSH ? WJ_PUSH : along + WJ_ADD;
        if (along > WJ_TOP)
            along = WJ_TOP;
        ent->velocity[0] = tx * along + nx * WJ_OFF;
        ent->velocity[1] = ty * along + ny * WJ_OFF;
        (void)into;
    }
    if (ent->velocity[2] < wj_up->value)
        ent->velocity[2] = wj_up->value;
    for (i = 0; i < 3; i++)
        pm->s.velocity[i] = COORD2SHORT(ent->velocity[i]);
    w->last = level.framenum;
    w->used++;
    gi.sound(ent, CHAN_VOICE, gi.soundindex(WJ_SOUND), 1, ATTN_NORM, 0);
    ent->client->fall_value = 0;
}
