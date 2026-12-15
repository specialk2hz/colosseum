// src/arsenal/ars_shock.c -- key 2: the shock scatter, an energy shotgun whose lightning finds its
// own targets (third version, 2026-12-14).
//
// The first two versions tagged players and set the tags off later, on shells and then on cells; in
// play that read as a shotgun with electricity attached, and a planted-charge rework was too close
// to the Riveter.  This one takes its mechanic from the arc shotgun of another game, as inspiration
// only (our own numbers, name and look): a pump gun that throws a few arcs of lightning which jump
// on from the player they hit to the players around them.
//
//   fire:   one pump.  Four arcs leave the gun in a spread around the aim, short ranged, and they
//           go where the gun points: there is no aim help (the first cut of this version bent the
//           arcs to players by itself, which he did not want).  An arc that hits a player jumps on
//           to a player near them, for about half; the arcs of one shot spread their jumps over
//           everybody near.  A hit staggers: half a second of slowed steps and a shaking screen
//           (the screen only, never the aim).  An arc stops at the first thing in its way.
//   +use:   Overcharge.  Held until full, then let go: the arcs leave as ONE long bolt along the
//           aim.  Where it ends, lightning comes down from the sky a moment later, with thunder,
//           and hurts everybody near; whoever it lands on is shocked, and when their shock is
//           over they go on arcing to the players around them for a while, unhurt themselves.  Let go early and nothing
//           happens and nothing is spent.
//
// It is a close-range gun that is at its best against players standing together; distance and
// cover beat it.  The Disruptor stands in
// for it in the inventory, on key 2; it never fires for a person (ARS_ShockThink takes the fire
// button from it).  Bots keep the stock gun.  It runs once a server frame for a person; the stagger
// runs once a frame for everybody from ars_status.c.  All numbers are drafts for play.

#include "../g_local.h"
#include "arsenal.h"

#define SHOCK_ARCS          4
#define SHOCK_ARC_DAMAGE    9       // an arc on a player: 36 with all four, so three pumps kill 100 health (it was 22: two)
#define SHOCK_RANGE         600.0f  // how far an arc reaches
#define SHOCK_SPREAD        500     // the spread of the four arcs around the aim (the stock shotgun's)
#define SHOCK_PUMP          12      // server frames between shots
#define SHOCK_CELLS         3       // cells a shot
#define CHAIN_R             200.0f  // an arc jumps to a player this near the one it hit
#define CHAIN_DAMAGE        5
#define STAGGER_FRAMES      5       // server frames a hit player is staggered
#define STAGGER_SPEED       0.5f    // their steps while staggered
#define STAGGER_SHAKE       2.5f    // degrees their view is thrown about
#define ARC_SHOWN           2       // server frames the arcs stay drawn
#define OVER_TIME           10      // server frames of holding +use to a full charge
#define OVER_CELLS          6
#define OVER_RANGE          2500.0f
#define OVER_DAMAGE         30      // the long bolt itself, on a player
#define OVER_WAIT           15      // server frames after a bolt before charging again
#define STRIKE_FRAMES       3       // server frames the lightning from the sky stands before it hurts
#define STRIKE_HEIGHT       2048.0f
#define STRIKE_DAMAGE       45      // at its foot
#define STRIKE_R            130.0f  // fading to nothing this far out; the shooter takes half
#define STRIKE_SHOCK        2.0f    // seconds of the shared shock on whoever it lands on
#define STRIKE_SHOCK_ARC    250.0f  // and how far that shock's own arcs reach
#define CARRY_FRAMES        50      // server frames a struck player goes on arcing to others after their own shock is over (they arc during it too)
#define CARRY_TICK          5       // server frames between those arcs
#define CARRY_DAMAGE        5       // each arc, on each player in reach
#define CARRY_R             250.0f
#define SHOCK_SOUND_ZAP     "weapons/tesla.wav"
#define SHOCK_SOUND_TAG     "world/spark5.wav"
#define SHOCK_SOUND_STRIKE  "arsenal/thunder.wav"   // our own, in the client pack (silent without it)
#define SHOCK_SOUND_CRACK   "weapons/rocklx1a.wav"  // the stock boom under it, so the strike is heard without the pack
#define SHOCK_SOUND_CHARGE  "weapons/bfg__l1a.wav"  // the hum while it overcharges
#define SHOCK_BLUE          0x74    // palette: the electric blue of the sparks
#define SHOCK_WHITE         0x0f

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_ShockThink
    int     next;       // framenum the next shot may leave (the pump)
    int     dry_next;
    int     charge;     // server frames +use has been held
    int     over_next;  // framenum charging may begin again
    edict_t *arc[SHOCK_ARCS];   // an unseen entity for each arc: its number tells the strokes apart
    int     arc_until;  // framenum they are hidden again
    int     strike_at;  // framenum the lightning from the sky hurts (0 = none coming)
    vec3_t  strike_pos;
} ars_shock_t;

static ars_shock_t ars_sk[MAX_CLIENTS];
static int ars_stagger[MAX_CLIENTS];    // framenum this player's stagger ends

// After an Overcharge strike: once the shock on a struck player has stopped hurting them, they stay
// live for a while and go on arcing to the players around them, without being hurt by it themselves.
typedef struct {
    int     from, until;    // framenums it runs between
    edict_t *by;            // whose strike it was: the arcs are theirs, and never hit them
} ars_carry_t;
static ars_carry_t ars_carry[MAX_CLIENTS];

static ars_shock_t *ARS_Sk(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_sk[c] : NULL;
}

static bool ARS_ShockOwns(edict_t *ent)
{
    return ARS_GunOn("shock") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_ShockInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_ShockOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Disruptor") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_Disintegrator, before it looks at the fire button.
void ARS_ShockThink(edict_t *ent)
{
    ars_shock_t *r = ARS_Sk(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_ShockOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_ShockHas(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Cells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !it || ent->client->pers.inventory[ITEM_INDEX(it)] >= n;
}

static bool ARS_ShockPay(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Cells");

    if (!ARS_ShockHas(ent, n))
        return false;
    if (!((int)dmflags->value & DF_INFINITE_AMMO) && it)
        ent->client->pers.inventory[ITEM_INDEX(it)] -= n;
    return true;
}

// Electric sparks: read by the client as count, position, direction, palette colour.
static void ARS_ShockSparks(vec3_t pos, vec3_t dir, int count, int colour)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_LASER_SPARKS);
    gi.WriteByte(count);
    gi.WritePosition(pos);
    gi.WriteDir(dir);
    gi.WriteByte(colour);
    gi.multicast(pos, MULTICAST_PVS);
}

static bool ARS_ArcIs(edict_t *ent, edict_t *b)
{
    return b && b->inuse && b->owner == ent && b->classname && !strcmp(b->classname, "ars_arc");
}

static void ARS_ArcHide(edict_t *ent, ars_shock_t *r)
{
    int i;

    for (i = 0; i < SHOCK_ARCS; i++)
        if (ARS_ArcIs(ent, r->arc[i]) && !(r->arc[i]->svflags & SVF_NOCLIENT)) {
            r->arc[i]->svflags |= SVF_NOCLIENT;
            gi.linkentity(r->arc[i]);
        }
}

// Each arc has an entity of its own that is never shown.  The client keeps one lightning stroke for
// each PAIR of entity numbers it is told about and a new stroke for the same pair replaces the old
// one, so four strokes to one player need four different numbers: these.
static edict_t *ARS_ArcEnt(edict_t *ent, ars_shock_t *r, int i)
{
    edict_t *b = r->arc[i];

    if (!ARS_ArcIs(ent, b)) {       // a map change or a reused slot leaves a stale pointer
        b = r->arc[i] = G_Spawn();
        b->classname = "ars_arc";
        b->owner = ent;
        b->movetype = MOVETYPE_NONE;
        b->solid = SOLID_NOT;
        b->svflags |= SVF_NOCLIENT;
        gi.linkentity(b);
    }
    return b;
}

// One arc drawn from the gun to where it ended: the tesla's lightning (plain beams were tried first
// and looked like lasers).  It is told as coming from the shooter, so on the shooter's own screen
// its near end follows them between server frames.
static void ARS_ArcShow(edict_t *ent, ars_shock_t *r, int i, vec3_t from, vec3_t to, int width)
{
    (void)width;
    ARS_Lightning(ent, ARS_ArcEnt(ent, r, i), from, to);
}

static void ARS_ShockCentre(edict_t *e, vec3_t out)
{
    VectorAdd(e->mins, e->maxs, out);
    VectorMA(e->s.origin, 0.5f, out, out);
}

// Somebody an arc may go to: alive, in the game, not the shooter.
static bool ARS_ShockTarget(edict_t *e, edict_t *shooter)
{
    return e->inuse && e != shooter && e->client && e->health > 0 && e->takedamage && e->solid != SOLID_NOT &&
           !G_IsObserver(e);
}

// A hit staggers: slowed steps and a shaking screen for a moment.
static void ARS_ShockStagger(edict_t *e)
{
    int c = e - g_edicts - 1;

    if (e->client && c >= 0 && c < MAX_CLIENTS)
        ars_stagger[c] = level.framenum + STAGGER_FRAMES;
}

// ars_status.c ARS_StatusMove: a staggered player's steps.
float ARS_ShockSlow(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS && level.framenum < ars_stagger[c]) ? STAGGER_SPEED : 1;
}

// ars_status.c, the end of each client's frame: a staggered player's view shakes and they spark.
void ARS_ShockTagFrame(edict_t *ent)
{
    vec3_t pos, up = { 0, 0, 1 };
    int c = ent - g_edicts - 1, i;

    if (!ent->client || c < 0 || c >= MAX_CLIENTS)
        return;
    if (ars_carry[c].until) {
        ars_carry_t *k = &ars_carry[c];
        edict_t *o;
        vec3_t a, b, d;
        int j;

        if (level.framenum >= k->until || ent->health < 1 || !k->by || !k->by->inuse)
            k->until = 0;
        else if (level.framenum >= k->from) {
            ARS_ShockCentre(ent, a);
            ARS_ShockSparks(a, up, 6, (Q_rand() & 1) ? SHOCK_BLUE : SHOCK_WHITE);   // still live, to look at
            if (!((level.framenum - k->from) % CARRY_TICK)) {
                for (j = 1, o = g_edicts + 1; j <= game.maxclients; j++, o++) {
                    if (o == ent || !ARS_ShockTarget(o, k->by))
                        continue;
                    ARS_ShockCentre(o, b);
                    if (Distance(a, b) > CARRY_R || gi.trace(a, NULL, NULL, b, ent, MASK_SOLID).fraction < 1)
                        continue;
                    ARS_Lightning(o, ent, b, a);
                    VectorSubtract(b, a, d);
                    VectorNormalize(d);
                    T_Damage(o, k->by, k->by, d, b, vec3_origin, CARRY_DAMAGE, 0, DAMAGE_ENERGY, MOD_SHOTGUN);
                }
            }
        }
    }
    if (level.framenum >= ars_stagger[c] || ent->health < 1)
        return;
    ARS_ShockCentre(ent, pos);
    ARS_ShockSparks(pos, up, 8, (Q_rand() & 1) ? SHOCK_BLUE : SHOCK_WHITE);
    for (i = 0; i < 3; i++)
        ent->client->ps.kick_angles[i] += crandom() * STAGGER_SHAKE;   // the screen only, never the aim
}

// An arc has reached a player: damage, stagger, sparks.
static void ARS_ShockHit(edict_t *e, edict_t *by, vec3_t from, int damage)
{
    vec3_t pos, dir, up = { 0, 0, 1 };

    ARS_ShockCentre(e, pos);
    VectorSubtract(pos, from, dir);
    VectorNormalize(dir);
    ARS_ShockSparks(pos, up, 12, SHOCK_WHITE);
    T_Damage(e, by, by, dir, pos, vec3_origin, damage, 4, DAMAGE_ENERGY, MOD_SHOTGUN);
    if (e->inuse && e->health > 0)
        ARS_ShockStagger(e);
}

// The jump of an arc: from the player it hit to a player near them and in sight.  The arcs of one
// shot spread their jumps: each goes to the nearest player no earlier arc of the shot has jumped
// to, and only when all near have had one does a player get a second.
static void ARS_ShockChain(edict_t *first, edict_t *shooter, edict_t **had, int *nhad)
{
    edict_t *e, *best = NULL, *again = NULL;
    vec3_t a, b;
    float d, bestd = CHAIN_R, againd = CHAIN_R;
    int i, j;

    ARS_ShockCentre(first, a);
    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (e == first || !ARS_ShockTarget(e, shooter))
            continue;
        ARS_ShockCentre(e, b);
        d = Distance(a, b);
        if (d >= CHAIN_R || gi.trace(a, NULL, NULL, b, first, MASK_SOLID).fraction < 1)
            continue;
        for (j = 0; j < *nhad && had[j] != e; j++)
            ;
        if (j < *nhad) {
            if (d < againd) {
                againd = d;
                again = e;
            }
        } else if (d < bestd) {
            bestd = d;
            best = e;
        }
    }
    if (!best)
        best = again;
    if (!best)
        return;
    if (*nhad < SHOCK_ARCS)
        had[(*nhad)++] = best;
    ARS_ShockCentre(best, b);
    ARS_Lightning(best, first, b, a);
    ARS_ShockHit(best, shooter, a, CHAIN_DAMAGE);
}

// One pump: four arcs in a spread around the aim, each a straight line that the shooter has to
// point.  (The version before bent each arc to a player in front of the gun by itself; he did not
// want the gun aiming for him.)  An arc that hits a player jumps on to somebody near them.
static void ARS_ShockFire(edict_t *ent, ars_shock_t *r, vec3_t eye, vec3_t muzzle, vec3_t forward, vec3_t right, vec3_t up)
{
    edict_t *had[SHOCK_ARCS], *e;
    vec3_t dir, end;
    trace_t tr;
    int nhad = 0, i;

    for (i = 0; i < SHOCK_ARCS; i++) {
        VectorMA(forward, crandom() * SHOCK_SPREAD / 8192.0f, right, dir);
        VectorMA(dir, crandom() * SHOCK_SPREAD / 8192.0f, up, dir);
        VectorNormalize(dir);
        VectorMA(eye, SHOCK_RANGE, dir, end);
        tr = gi.trace(eye, NULL, NULL, end, ent, MASK_SHOT);
        ARS_ArcShow(ent, r, i, muzzle, tr.endpos, 3);
        if (tr.fraction >= 1 || (tr.surface && (tr.surface->flags & SURF_SKY)))
            continue;
        e = tr.ent;
        if (e && ARS_ShockTarget(e, ent)) {
            ARS_ShockHit(e, ent, eye, SHOCK_ARC_DAMAGE);
            if (e->inuse && e->client)
                ARS_ShockChain(e, ent, had, &nhad);
        } else {
            ARS_ShockSparks(tr.endpos, tr.plane.normal, 8, (i & 1) ? SHOCK_WHITE : SHOCK_BLUE);
            if (e && e->takedamage)     // something that is not a player: it is hurt, nothing jumps
                T_Damage(e, ent, ent, dir, tr.endpos, tr.plane.normal, SHOCK_ARC_DAMAGE, 4, DAMAGE_ENERGY, MOD_SHOTGUN);
        }
    }
}

// The lightning from the sky, drawn: a few strokes side by side from the ceiling or sky down to the
// spot, and a white flash at its foot.
static void ARS_ShockBolt(edict_t *ent, ars_shock_t *r, vec3_t pos)
{
    vec3_t top, a, up = { 0, 0, 1 };
    trace_t tr;
    int i;

    VectorCopy(pos, top);
    top[2] += STRIKE_HEIGHT;
    tr = gi.trace(pos, NULL, NULL, top, NULL, MASK_SOLID);
    for (i = 0; i < 3; i++) {
        VectorCopy(tr.endpos, a);
        a[0] += crandom() * 14;
        a[1] += crandom() * 14;
        ARS_Lightning(ARS_ArcEnt(ent, r, i), world, pos, a);     // a pair of numbers of its own for each stroke
    }
    ARS_ShockSparks(pos, up, 40, SHOCK_WHITE);
}

// It lands: everybody near its foot is hurt, less the farther out; the shooter takes half.  Whoever
// it hurt and did not kill is shocked.
static void ARS_ShockLand(edict_t *by, vec3_t pos)
{
    edict_t *e;
    vec3_t c, d;
    float dist;
    int i, dmg;

    gi.positioned_sound(pos, world, CHAN_AUTO, gi.soundindex(SHOCK_SOUND_ZAP), 1, ATTN_NORM, 0);
    for (i = 1, e = g_edicts + 1; i <= game.maxclients; i++, e++) {
        if (!e->inuse || !e->client || e->health < 1 || !e->takedamage || e->solid == SOLID_NOT)
            continue;
        ARS_ShockCentre(e, c);
        dist = Distance(c, pos) - 16;
        if (dist < 0)
            dist = 0;
        if (dist >= STRIKE_R || gi.trace(pos, NULL, NULL, c, NULL, MASK_SOLID).fraction < 1)
            continue;
        dmg = (int)(STRIKE_DAMAGE * (1 - dist / STRIKE_R));
        if (e == by)
            dmg /= 2;
        if (dmg < 1)
            continue;
        VectorSubtract(c, pos, d);
        VectorNormalize(d);
        T_Damage(e, by, by, d, c, vec3_origin, dmg, 20, DAMAGE_ENERGY, MOD_SHOTGUN);
        if (e->inuse && e->health > 0 && e != by) {
            ARS_AfflictShock(e, by, STRIKE_SHOCK, STRIKE_SHOCK_ARC);
            // the arcs to others start with the shock and go on for CARRY_FRAMES after it: 7 s in all
            // (at first they only began when the shock had ended)
            ars_carry[i - 1].from = level.framenum;
            ars_carry[i - 1].until = level.framenum + (int)(STRIKE_SHOCK * BASE_FRAMERATE) + CARRY_FRAMES;
            ars_carry[i - 1].by = by;
        }
    }
}

// Overcharge let go at full: one long bolt along the aim, and the sky answers where it ends.
static void ARS_ShockOver(edict_t *ent, ars_shock_t *r, vec3_t eye, vec3_t muzzle, vec3_t forward)
{
    vec3_t end;
    trace_t tr;
    int i;

    VectorMA(eye, OVER_RANGE, forward, end);
    tr = gi.trace(eye, NULL, NULL, end, ent, MASK_SHOT);
    for (i = 0; i < SHOCK_ARCS; i++)
        ARS_ArcShow(ent, r, i, muzzle, tr.endpos, 4 + i);   // all the arcs as one thick bolt
    r->arc_until = level.framenum + ARC_SHOWN + 1;
    if (tr.fraction < 1 && tr.ent && tr.ent->takedamage)
        T_Damage(tr.ent, ent, ent, forward, tr.endpos, tr.plane.normal, OVER_DAMAGE, 10, DAMAGE_ENERGY, MOD_SHOTGUN);
    if (tr.surface && (tr.surface->flags & SURF_SKY))
        return;         // into the sky: nothing comes back
    VectorMA(tr.endpos, tr.fraction < 1 ? -6 : 0, forward, r->strike_pos);
    r->strike_at = level.framenum + STRIKE_FRAMES;
    ARS_ShockBolt(ent, r, r->strike_pos);
    gi.positioned_sound(r->strike_pos, world, CHAN_AUTO, gi.soundindex(SHOCK_SOUND_STRIKE), 1, ATTN_NORM, 0);
    gi.positioned_sound(r->strike_pos, world, CHAN_AUTO, gi.soundindex(SHOCK_SOUND_CRACK), 1, ATTN_NORM, 0);
}

// Once a server frame for each person.
void ARS_ShockFrame(edict_t *ent)
{
    ars_shock_t *r = ARS_Sk(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye, muzzle;
    bool attack, use, dry = false;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    if (level.framenum >= r->arc_until)
        ARS_ArcHide(ent, r);
    if (r->strike_at) {         // a strike already called comes down whatever its caller does next
        if (level.framenum >= r->strike_at) {
            r->strike_at = 0;
            ARS_ShockLand(ent, r->strike_pos);
        } else
            ARS_ShockBolt(ent, r, r->strike_pos);
    }
    if (level.intermission_framenum || !ARS_ShockInHand(ent)) {
        r->charge = 0;
        return;
    }
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;
    VectorMA(eye, 14, forward, muzzle);     // where the arcs leave: low and right of the eye
    VectorMA(muzzle, 6, right, muzzle);
    VectorMA(muzzle, -8, up, muzzle);

    if (attack && level.framenum >= r->next && !r->charge) {
        if (ARS_ShockPay(ent, SHOCK_CELLS)) {
            r->next = level.framenum + SHOCK_PUMP;
            r->arc_until = level.framenum + ARC_SHOWN;
            ARS_ShockFire(ent, r, eye, muzzle, forward, right, up);
            gi.sound(ent, CHAN_AUTO, gi.soundindex(SHOCK_SOUND_TAG), 1, ATTN_NORM, 0);
            gi.WriteByte(svc_muzzleflash);
            gi.WriteShort(ent - g_edicts);
            gi.WriteByte(MZ_BLUEHYPERBLASTER | (cl->silencer_shots ? MZ_SILENCED : 0));     // an energy gun's report and a blue flash
            gi.multicast(ent->s.origin, MULTICAST_PVS);
            cl->kick_angles[0] = -3;
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        } else
            dry = true;
    } else if (use && level.framenum >= r->over_next && level.framenum >= r->next) {
        if (!ARS_ShockHas(ent, OVER_CELLS))
            dry = true;
        else {
            if (!r->charge)
                gi.sound(ent, CHAN_WEAPON, gi.soundindex(SHOCK_SOUND_CHARGE), 1, ATTN_NORM, 0);
            if (r->charge < OVER_TIME)
                r->charge++;
            ARS_ShockSparks(muzzle, forward, 2 + r->charge / 2, (r->charge & 1) ? SHOCK_WHITE : SHOCK_BLUE);
        }
    } else if (!use && r->charge) {
        if (r->charge >= OVER_TIME && ARS_ShockPay(ent, OVER_CELLS)) {
            r->over_next = level.framenum + OVER_WAIT;
            r->next = level.framenum + SHOCK_PUMP;
            ARS_ShockOver(ent, r, eye, muzzle, forward);
            gi.sound(ent, CHAN_WEAPON, gi.soundindex(SHOCK_SOUND_ZAP), 1, ATTN_NORM, 0);
            gi.WriteByte(svc_muzzleflash);
            gi.WriteShort(ent - g_edicts);
            gi.WriteByte(MZ_BLUEHYPERBLASTER | (cl->silencer_shots ? MZ_SILENCED : 0));
            gi.multicast(ent->s.origin, MULTICAST_PVS);
            cl->kick_angles[0] = -5;
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        }
        r->charge = 0;      // let go early: nothing happens, nothing is spent
    }
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: the overcharge while it is held, otherwise the pump coming ready.
int ARS_ShockGauge(edict_t *ent, const char **label)
{
    ars_shock_t *r = ARS_Sk(ent);
    int left;

    if (!r || !ARS_ShockInHand(ent))
        return -1;
    if (r->charge) {
        *label = "CHARGE";
        return r->charge * 10 / OVER_TIME;
    }
    left = r->next - level.framenum;
    *label = "PUMP";
    return left <= 0 ? 10 : 10 - (left * 10 + SHOCK_PUMP - 1) / SHOCK_PUMP;
}

// Cells for a shot (ars_select.c: a gun with no ammo cannot be chosen).
bool ARS_ShockAmmo(edict_t *ent)
{
    return ARS_ShockHas(ent, SHOCK_CELLS);
}

void ARS_ShockPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("shock")) {
        gi.soundindex(SHOCK_SOUND_ZAP);
        gi.soundindex(SHOCK_SOUND_TAG);
        gi.soundindex(SHOCK_SOUND_STRIKE);
        gi.soundindex(SHOCK_SOUND_CRACK);
        gi.soundindex(SHOCK_SOUND_CHARGE);
    }
}

// A player leaves or starts a new life: their gun state goes, and the stagger on them.
void ARS_ShockClear(edict_t *ent)
{
    ars_shock_t *r = ARS_Sk(ent);
    int c = ent - g_edicts - 1, i;

    if (r) {
        for (i = 0; i < SHOCK_ARCS; i++)
            if (ARS_ArcIs(ent, r->arc[i]))
                G_FreeEdict(r->arc[i]);
        memset(r, 0, sizeof(*r));
    }
    if (c >= 0 && c < MAX_CLIENTS) {
        ars_stagger[c] = 0;
        memset(&ars_carry[c], 0, sizeof(ars_carry[c]));
    }
}
