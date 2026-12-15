/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_status.c -- the shared effects a hit can leave on a player (first version,
// 2026-12-12, sized for the saber's colour abilities; the flare, flamethrower and freeze guns are to
// reuse it).  Four of them, each with a look everyone sees on the victim (flames for fire,
// strokes of lightning for shock, flies for poison, a blue shell for cold) and something on the victim's own screen (a tint or a shake):
//   fire    burns for a few seconds; standing in water puts it out
//   poison  health ticks down past armor; anything that heals cures it; players who come near catch it
//   cold    the player moves slower (the full freeze comes with the freeze guns)
//   flash   a person's screen goes white and clears; a bot cannot fire and its aim wanders
//   fuel    soaked: harmless until any fire touches them, then they burn three times as long; water washes it off
//   shock   hurts like fire while the screen shakes, aim untouched, and at the hit an arc jumps to players standing near
// All of them end when the player dies.  It runs for people and bots alike.
//
// Every number below is a draft to change after play.

#include "g_local.h"
#include "arsenal/arsenal.h"

#define FIRE_TIME       3.0f    // seconds
#define FIRE_TICK       5       // server frames between burns
#define FIRE_DAMAGE     3       // each burn: 18 in all, so two saber cuts and their burn do not kill 100 health
// The flame itself.  FIRE_OWN_MODEL 1: the mod's own flame sprites (tools/arsenal/mkfire.py, in the
// client pack), built from filmed fire that is in the public domain: a standing fire in a player's
// height and a small one for a flare, the same film as the flamethrower's puffs, so every fire of the
// mod has one, realistic look.  (WOD-X's flame model, then flames drawn by formula, were used before:
// the one did not go with the flamethrower's stream, the other read as a cartoon.)  0: Quake 2's
// own big explosion sprite, whose last frames are plain flames, stands in and needs no pack.
#define FIRE_OWN_MODEL  1
#define FIRE_MODEL      "sprites/arsflame.sp2"      // 84 units tall, its foot at the origin
#define FIRE_MODEL_SMALL "sprites/arsflame_s.sp2"   // the same at 0.4 of the size
#define FIRE_LOOP0      0       // its frames, over and over
#define FIRE_LOOPN      10      // mkfire.py FLAME_FRAMES
#define FIRE_DIP        0.3f    // chance each server frame that a flame's light is out for that frame
#define FIRE_FLAMES     (FIRE_OWN_MODEL ? 1 : 2)    // flames on a burning player
#define FIRE_FRAME0     8       // the big explosion sprite ends in plain orange flames: frames 8..11
#define FIRE_FRAMES     4
#define FIRE_SPRITE_UP  62.0f   // the sprite's flames stand in its lower half: raised so their foot is where we want it
#define POISON_TIME     6.0f
#define POISON_TICK     5
#define POISON_DAMAGE   2       // 24 in all, past armor
#define POISON_SPREAD   96.0f   // it passes to players who come this near a poisoned one, for the time it has left
#define COLD_TIME       3.0f
#define COLD_SPEED      0.5f    // share of the player's speed left
#define SHOCK_TIME      3.0f    // as long as fire, and it hurts the same (Billy, 2026-12-12)
#define SHOCK_TICK      5
#define SHOCK_DAMAGE    3       // 18 in all, with the screen shaking the whole time
#define SHOCK_SHAKE     3.0f    // degrees the view is thrown about
#define SHOCK_ARC_R     150.0f  // an arc reaches other players this near the one hit
#define SHOCK_ARC_DMG   15
#define FLASH_TIME      1.5f    // blinded: a person's screen goes white and clears; a bot cannot fire and loses its aim
#define FLASH_AIM       40.0f   // degrees a blinded bot's aim is thrown about
#define FUEL_TIME       15.0f   // soaked in the flamethrower's fuel: nothing happens until a fire reaches them
#define FUEL_FIRE_TIME  9.0f    // then they burn this long, three times the usual

typedef struct {
    int     until[ARS_STATUS_COUNT];    // framenum each effect ends, 0 = not on
    edict_t *by[ARS_STATUS_COUNT];      // who gets the credit
    edict_t *flame[FIRE_FLAMES];
    int     health;                     // at the end of the last frame: a rise cures poison
} ars_status_t;

static ars_status_t ars_status[MAX_CLIENTS];

static ars_status_t *ARS_Status(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_status[c] : NULL;
}

static void ARS_StatusPuff(edict_t *ent, int count, int colour)
{
    vec3_t pos, up = { 0, 0, 1 };

    VectorCopy(ent->s.origin, pos);
    pos[0] += crandom() * 10;
    pos[1] += crandom() * 10;
    pos[2] += crandom() * 20;
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_LASER_SPARKS);  // read by the client as count, position, direction, palette colour
    gi.WriteByte(count);
    gi.WritePosition(pos);
    gi.WriteDir(up);
    gi.WriteByte(colour);
    gi.multicast(pos, MULTICAST_PVS);
}

// The tesla mine's lightning, from one entity to another (Billy: that is the look shock is to have).
static void ARS_StatusLightning(edict_t *to, edict_t *from, vec3_t end, vec3_t start)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_LIGHTNING);     // read as two entity numbers and two positions, as the tesla writes it
    gi.WriteShort(to - g_edicts);
    gi.WriteShort(from - g_edicts);
    gi.WritePosition(end);
    gi.WritePosition(start);
    gi.multicast(start, MULTICAST_PVS);
}

// The shock scatter's Discharge is the same shock made bigger: it lasts longer, its arcs reach
// farther and so does the lightning that comes off the victim.  Set for the length of one
// ARS_Afflict call (the arcs, the time) and remembered per victim (the lightning's reach).
static float ars_shock_secs, ars_shock_arc;
static int ars_shock_wide[MAX_CLIENTS];     // framenum until which this player's lightning is the big one

// For other files (ars_shock.c).
void ARS_Lightning(edict_t *to, edict_t *from, vec3_t end, vec3_t start)
{
    ARS_StatusLightning(to, from, end, start);
}

// While a player is shocked: lightning comes off them, a new stroke each frame to somewhere close by.
static void ARS_StatusZap(edict_t *ent)
{
    vec3_t start, end;

    VectorCopy(ent->s.origin, start);
    start[2] += 8;
    VectorCopy(start, end);
    {
        int c = ent - g_edicts - 1;
        float k = (c >= 0 && c < MAX_CLIENTS && level.framenum < ars_shock_wide[c]) ? 2.2f : 1;

        end[0] += crandom() * 90 * k;
        end[1] += crandom() * 90 * k;
        end[2] += crandom() * 50 * k;
    }
    ARS_StatusLightning(ent, ent, end, start);
}

// The arc from a shocked player to one standing near.
static void ARS_StatusArc(edict_t *from, edict_t *to)
{
    ARS_StatusLightning(to, from, to->s.origin, from->s.origin);
}

// A fire's light: Quake 2's yellow light and its red one together, which add up to a steady warm
// orange.  The flicker is in the flame, not the colour: whatever carries the light is moved a few
// units every server frame, so the light on the walls wavers.  (Switching between the yellow and the
// red light was tried and looked unnatural.)  For every flame of the mod.
int ARS_FireGlow(void)
{
    static int dim;

    // It also dips: about one server frame in four the light is a smaller one (EF_PLASMA, radius 130
    // against 200), never two frames running, so it gutters without going out. The client draws one
    // light per entity (an else-if chain), so EF_FLAG1 beside EF_HYPERBLASTER adds nothing.
    if (!dim && random() < FIRE_DIP) {
        dim = 1;
        return EF_PLASMA;
    }
    dim = 0;
    return EF_HYPERBLASTER;
}

// One flame entity this server frame, its foot at `foot`: model or sprite, its frame moved on, its
// light.  For a burning player and for a flare.
void ARS_Flame(edict_t *f, vec3_t foot, bool small)
{
    // sprite stand-in for a small flame: frame 12 is a small one, 10 a taller one
    static const int flicker[6] = { 12, 12, 10, 12, 10, 10 };

    VectorCopy(foot, f->s.origin);
    if (FIRE_OWN_MODEL) {
        f->s.modelindex = gi.modelindex(small ? FIRE_MODEL_SMALL : FIRE_MODEL);
        f->s.renderfx = 0;
        f->s.frame = FIRE_LOOP0 + (level.framenum + (f - g_edicts)) % FIRE_LOOPN;
    } else {
        f->s.modelindex = gi.modelindex("sprites/s_explo2.sp2");
        f->s.renderfx = RF_TRANSLUCENT;
        f->s.frame = small ? flicker[level.framenum % 6] : FIRE_FRAME0 + (level.framenum + (f - g_edicts)) % FIRE_FRAMES;
        f->s.origin[2] += FIRE_SPRITE_UP;
    }
    f->s.effects = ARS_FireGlow();
    gi.linkentity(f);
}

// g_spawn.c, through ARS_FlarePrecache, at each map's start: the flame models are named before
// anyone connects.
void ARS_FlamePrecache(void)
{
    if (FIRE_OWN_MODEL) {
        gi.modelindex(FIRE_MODEL);
        gi.modelindex(FIRE_MODEL_SMALL);
    }
}

// Fire on a player is real flame: the last frames of Quake 2's big explosion sprite, which are
// plain orange flames with no white in them, kept on the body, with a glow.
static bool ARS_StatusIsFlame(edict_t *ent, edict_t *f)
{
    return f && f->inuse && f->owner == ent && f->classname && !strcmp(f->classname, "ars_flame");
}

static void ARS_StatusFlames(edict_t *ent, ars_status_t *st, bool on)
{
    edict_t *f;
    vec3_t foot;
    int i;

    for (i = 0; i < FIRE_FLAMES; i++) {
        f = st->flame[i];
        if (!ARS_StatusIsFlame(ent, f)) {   // a map change or a reused slot leaves a stale pointer
            st->flame[i] = NULL;
            if (!on)
                continue;
            f = st->flame[i] = G_Spawn();
            f->classname = "ars_flame";
            f->owner = ent;
            f->movetype = MOVETYPE_NONE;
            f->solid = SOLID_NOT;
        }
        if (!on) {
            G_FreeEdict(f);
            st->flame[i] = NULL;
            continue;
        }
        VectorCopy(ent->s.origin, foot);
        foot[0] += crandom() * (FIRE_OWN_MODEL ? 4 : 6);
        foot[1] += crandom() * (FIRE_OWN_MODEL ? 4 : 6);
        foot[2] += i ? -8 : -24;    // one from the feet, a second (sprites only) from the waist
        ARS_Flame(f, foot, false);
        if (i)
            f->s.effects = 0;       // one of them gives the light
    }
}

void ARS_Afflict(edict_t *victim, edict_t *attacker, int kind);

// The big shock: `secs` long, arcs to players within `arc` units.
void ARS_AfflictShock(edict_t *victim, edict_t *attacker, float secs, float arc)
{
    int c = victim - g_edicts - 1;

    ars_shock_secs = secs;
    ars_shock_arc = arc;
    ARS_Afflict(victim, attacker, ARS_SHOCK);
    ars_shock_secs = ars_shock_arc = 0;
    if (c >= 0 && c < MAX_CLIENTS)
        ars_shock_wide[c] = level.framenum + (int)(secs * BASE_FRAMERATE);
}

// A hit leaves an effect on a player.  A second hit starts its time again.
void ARS_Afflict(edict_t *victim, edict_t *attacker, int kind)
{
    static const float secs[ARS_STATUS_COUNT] = { FIRE_TIME, POISON_TIME, COLD_TIME, SHOCK_TIME, FLASH_TIME, FUEL_TIME };
    ars_status_t *st = ARS_Status(victim);
    edict_t *e;
    vec3_t d;
    bool was;
    int i, until;

    if (!ARS_Enabled() || !st || kind < 0 || kind >= ARS_STATUS_COUNT || victim->health < 1)
        return;
    // Fuel and fire meet, whichever comes second: the fuel is used up and the fire lasts far longer.
    if (kind == ARS_FUEL && st->until[ARS_FIRE])
        kind = ARS_FIRE, st->until[ARS_FUEL] = 1;
    was = st->until[kind] != 0;     // a flare renews fire every frame: no sound each time
    until = level.framenum + (int)((kind == ARS_SHOCK && ars_shock_secs > 0 ? ars_shock_secs : secs[kind]) * BASE_FRAMERATE);
    if (kind == ARS_FIRE && st->until[ARS_FUEL]) {
        until = level.framenum + (int)(FUEL_FIRE_TIME * BASE_FRAMERATE);
        st->until[ARS_FUEL] = 0;
        gi.sound(victim, CHAN_BODY, gi.soundindex("player/burn2.wav"), 1, ATTN_NORM, 0);
    }
    if (until > st->until[kind])    // a new hit never shortens what is already on
        st->until[kind] = until;
    st->by[kind] = attacker;
    st->health = victim->health;
    switch (kind) {
    case ARS_FIRE:
        if (!was)
            gi.sound(victim, CHAN_BODY, gi.soundindex("player/burn1.wav"), 1, ATTN_NORM, 0);
        break;
    case ARS_COLD:
        ARS_StatusPuff(victim, 30, 0x0f);
        break;
    case ARS_SHOCK:
        gi.sound(victim, CHAN_BODY, gi.soundindex("world/spark5.wav"), 1, ATTN_NORM, 0);
        for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
            if (!e->inuse || e == victim || e == attacker || e->health < 1 || !e->takedamage)
                continue;
            VectorSubtract(e->s.origin, victim->s.origin, d);
            if (VectorLength(d) > (ars_shock_arc > 0 ? ars_shock_arc : SHOCK_ARC_R) || !CanDamage(e, victim))
                continue;
            ARS_StatusArc(victim, e);
            VectorNormalize(d);
            T_Damage(e, attacker, attacker, d, e->s.origin, vec3_origin, SHOCK_ARC_DMG, 0, DAMAGE_ENERGY,
                     MOD_CHAINFIST);
        }
        break;
    }
}

static edict_t *ARS_StatusBy(edict_t *ent, ars_status_t *st, int kind)
{
    edict_t *by = st->by[kind];

    return (by && by->inuse && by->client) ? by : ent;  // gone: nobody's kill
}

static void ARS_StatusTint(gclient_t *cl, float r, float g, float b, float a)
{
    float *v = cl->ps.blend, a2 = v[3] + (1 - v[3]) * a, a3;

    if (a2 <= 0)
        return;
    a3 = v[3] / a2;
    v[0] = v[0] * a3 + r * (1 - a3);
    v[1] = v[1] * a3 + g * (1 - a3);
    v[2] = v[2] * a3 + b * (1 - a3);
    v[3] = a2;
}

// Poison is catching: anyone who comes near a poisoned player has it too, for the time theirs has
// left (so it dies out, however many it passes through).  Never the one who started it.
static void ARS_StatusSpread(edict_t *ent, ars_status_t *st)
{
    ars_status_t *o;
    edict_t *e;
    vec3_t d;
    int i;

    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (!e->inuse || e == ent || e == st->by[ARS_POISON] || e->health < 1 || e->deadflag || !e->takedamage)
            continue;
        if ((o = ARS_Status(e)) == NULL || o->until[ARS_POISON])
            continue;
        VectorSubtract(e->s.origin, ent->s.origin, d);
        if (VectorLength(d) > POISON_SPREAD || !CanDamage(e, ent))
            continue;
        o->until[ARS_POISON] = st->until[ARS_POISON];
        o->by[ARS_POISON] = st->by[ARS_POISON];
        o->health = e->health;
    }
}

// p_view.c, at the end of each client's frame, after the stock effects and screen tint are set.
void ARS_StatusFrame(edict_t *ent)
{
    ars_status_t *st = ARS_Status(ent);
    gclient_t *cl = ent->client;
    bool fire, poison, cold, shock;
    float left;
    int i;

    if (!st || !ARS_Enabled())
        return;
    ARS_SweeperShell(ent);
    ARS_ShockTagFrame(ent);
    ARS_OverBurnFrame(ent);
    if (ent->health < 1 || ent->deadflag || level.intermission_framenum) {
        memset(st->until, 0, sizeof(st->until));
        ARS_StatusFlames(ent, st, false);
        return;
    }
    if (st->until[ARS_POISON] && ent->health > st->health)
        st->until[ARS_POISON] = 0;      // healed: cured
    if (st->until[ARS_FIRE] && ent->waterlevel >= 2)
        st->until[ARS_FIRE] = 0;        // put out
    if (st->until[ARS_FUEL] && ent->waterlevel >= 2)
        st->until[ARS_FUEL] = 0;        // washed off
    for (i = 0; i < ARS_STATUS_COUNT; i++)
        if (st->until[i] && level.framenum >= st->until[i])
            st->until[i] = 0;
    fire = st->until[ARS_FIRE] != 0;
    ARS_StatusFlames(ent, st, fire);
    poison = st->until[ARS_POISON] != 0;
    cold = st->until[ARS_COLD] != 0;
    shock = st->until[ARS_SHOCK] != 0;

    if (st->until[ARS_FUEL]) {      // soaked: brown drips, and a murky screen for the one soaked
        ARS_StatusPuff(ent, 8, 0x50 + (Q_rand() & 3));
        ARS_StatusTint(cl, 0.45f, 0.35f, 0.1f, 0.18f);
    }
    if (fire) {
        ARS_FuelIgnite(ent->s.origin, 30, ARS_StatusBy(ent, st, ARS_FIRE));  // a burning player lights fuel they touch
        ARS_StatusPuff(ent, 8, 0xe0 + (Q_rand() & 3));
        ARS_StatusTint(cl, 1.0f, 0.45f, 0.0f, 0.22f);
        if (!(level.framenum % FIRE_TICK))
            T_Damage(ent, ARS_StatusBy(ent, st, ARS_FIRE), ARS_StatusBy(ent, st, ARS_FIRE), vec3_origin,
                     ent->s.origin, vec3_origin, FIRE_DAMAGE, 0, 0, MOD_CHAINFIST);
    }
    if (poison && ent->health > 0) {
        ent->s.effects |= EF_FLIES;
        ARS_StatusPuff(ent, 10, 0xd0 + (Q_rand() & 3));
        ARS_StatusTint(cl, 0.0f, 0.9f, 0.1f, 0.22f);
        if (!(level.framenum % POISON_TICK))
            T_Damage(ent, ARS_StatusBy(ent, st, ARS_POISON), ARS_StatusBy(ent, st, ARS_POISON), vec3_origin,
                     ent->s.origin, vec3_origin, POISON_DAMAGE, 0, DAMAGE_NO_ARMOR, MOD_CHAINFIST);
        ARS_StatusSpread(ent, st);
    }
    if (cold) {
        ent->s.effects |= EF_COLOR_SHELL;   // the one effect with a shell: frozen blue
        ent->s.renderfx |= RF_SHELL_BLUE;
        ARS_StatusPuff(ent, 8, 0x0f);
        ARS_StatusPuff(ent, 8, 0x74);
        ARS_StatusTint(cl, 0.3f, 0.6f, 1.0f, 0.22f);
    }
    if (shock) {
        ARS_StatusZap(ent);     // the tesla's lightning
        if (!(level.framenum % SHOCK_TICK))
            T_Damage(ent, ARS_StatusBy(ent, st, ARS_SHOCK), ARS_StatusBy(ent, st, ARS_SHOCK), vec3_origin,
                     ent->s.origin, vec3_origin, SHOCK_DAMAGE, 0, DAMAGE_ENERGY, MOD_CHAINFIST);
        for (i = 0; i < 3; i++)
            cl->ps.kick_angles[i] += crandom() * SHOCK_SHAKE;   // the screen only, never the aim
    }
    if (st->until[ARS_FLASH]) {
        left = (st->until[ARS_FLASH] - level.framenum) / (FLASH_TIME * BASE_FRAMERATE);
        ARS_StatusTint(cl, 1.0f, 1.0f, 1.0f, left > 0.6f ? 0.97f : 0.97f * left / 0.6f);   // white, then it clears
        ARS_StatusPuff(ent, 10, 0x0f);  // seen by the others: white sparks about the head
    }
    st->health = ent->health;
}

// p_client.c ClientThink, before the move is made: a cold player moves slower.
void ARS_StatusMove(edict_t *ent, usercmd_t *ucmd)
{
    ars_status_t *st = ARS_Status(ent);

    if (!st || !ARS_Enabled())
        return;
    if (st->until[ARS_FLASH] && (ent->flags & (FL_BOT | FL_BOTCLIENT))) {
        ucmd->buttons &= ~BUTTON_ATTACK;    // a blinded bot: no shooting, and it looks about wildly
        ucmd->angles[YAW] += ANGLE2SHORT(crandom() * FLASH_AIM);
        ucmd->angles[PITCH] += ANGLE2SHORT(crandom() * FLASH_AIM * 0.3f);
    }
    {   // staggered by the shock scatter: slowed steps for a moment
        float k = ARS_ShockSlow(ent);

        k *= ARS_SpinSlow(ent);     // and winding up the Spin-up
        if (k < 1) {
            ucmd->forwardmove *= k;
            ucmd->sidemove *= k;
        }
    }
    if (!st->until[ARS_COLD])
        return;
    ucmd->forwardmove *= COLD_SPEED;
    ucmd->sidemove *= COLD_SPEED;
}

bool ARS_StatusOn(edict_t *ent, int kind)
{
    ars_status_t *st = ARS_Status(ent);

    return st && kind >= 0 && kind < ARS_STATUS_COUNT && st->until[kind] != 0;
}

void ARS_StatusClear(edict_t *ent)
{
    ars_status_t *st = ARS_Status(ent);

    if (st) {
        ARS_StatusFlames(ent, st, false);
        memset(st, 0, sizeof(*st));
    }
}
