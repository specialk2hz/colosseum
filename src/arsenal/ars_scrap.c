/*
This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.
*/
// src/arsenal/ars_scrap.c -- key 2: the Scrapper, a shotgun whose shot bounces (first version,
// 2026-12-14).  One of two candidates for the key's fifth place, built side by side with the
// Blunderbuss (ars_blunder.c) so that they can be compared in play; the design card is the owner's.
//
//   fire:   a wide burst of glowing metal shards.  They are things that fly, not instant hits: they
//           drop a little, have to be led at range, and bounce off walls, floors and ceilings,
//           slower and weaker each time, so a shot can be banked around a corner.
//   +use:   Slag slug.  One slow heavy lump.  On a second press while it flies it bursts into a
//           shower of shards that rains on what is under it; it also bursts where it lands.
//
// A shard that has bounced can hurt its shooter, and so can the slug's shards (at half).  The saber
// and the chainsaw turn shards as they turn other shots.  The Prox Launcher stands in for it in the
// inventory; it never fires for a person (ARS_ScrapThink takes the fire button).  Bots keep the
// stock gun.  It runs on shells.  Every number is a draft for play.

#include "../g_local.h"
#include "arsenal.h"

#define SHARD_COUNT         10
#define SHARD_SPEED         1500.0f     // 1100 at first
#define SHARD_GRAVITY       0.4f    // share of normal gravity: they cross a hallway before they reach the floor
#define SHARD_HSPREAD       1000
#define SHARD_VSPREAD       600
#define SHARD_DAMAGE        11      // before a bounce: 110 with all ten
#define SHARD_DAMAGE_1      8       // after one bounce
#define SHARD_DAMAGE_2      5       // after two
#define SHARD_CONTACTS      3       // the third surface it meets ends it
#define SHARD_KEEP          0.85f   // share of its speed kept at a bounce, on top of what the bounce itself takes
#define SHARD_LIFE          25      // server frames
#define SCRAP_PUMP          11      // server frames between shots, fire and slug alike
#define SCRAP_SHELLS        2
#define SLUG_SPEED          1100.0f     // 900 at first
#define SLUG_GRAVITY        0.5f
#define SLUG_DAMAGE         40      // the lump itself, on a player
#define SLUG_SHARDS         40      // burst in the air or on a surface: a storm (16 was a drizzle)
#define SLUG_SHARDS_HIT     10      // burst on a player it hit: they are all inside that player
#define SLUG_CONE           0.3f    // the storm's spread, as a slope off straight down (about 17 degrees; 0.6 was too thin)
#define SLUG_SHARD_DAMAGE   6       // a storm shard: there are many (4 at first: too weak)
#define SLUG_SHARD_SPEED    850.0f
#define SLUG_LIFE           30      // server frames in flight before it bursts by itself
#define SHARD_MODEL         "models/objects/debris2/tris.md2"
#define SLUG_MODEL          "models/objects/debris1/tris.md2"
// Sounds of our own, in the client pack (silent without it).  The shot is layered over the super
// shotgun's, which comes with the muzzle flash; the burst over the stock explosion's.
#define SCRAP_SOUND_FIRE    "arsenal/scrapper_fire.wav"
#define SCRAP_SOUND_SLUG    "arsenal/scrapper_slug.wav"
#define SCRAP_SOUND_BURST   "arsenal/scrapper_burst.wav"
#define SCRAP_SOUND_RIC     "arsenal/scrapper_ric%d.wav"    // 1 to 3

typedef struct {
    bool    attack;     // the fire button, taken from the stand-in by ARS_ScrapThink
    bool    use_was;    // +use last frame: the slug goes on a press
    int     next;       // framenum the next shot may leave
    int     dry_next;
    edict_t *slug;      // the slug in flight
} ars_scrap_t;

static ars_scrap_t ars_sc[MAX_CLIENTS];

void ars_shard_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
void ars_slug_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf);
void ars_slug_think(edict_t *self);

static ars_scrap_t *ARS_Sc(edict_t *ent)
{
    int c = ent - g_edicts - 1;

    return (ent->client && c >= 0 && c < MAX_CLIENTS) ? &ars_sc[c] : NULL;
}

static bool ARS_ScrapOwns(edict_t *ent)
{
    return ARS_GunOn("scrapper") && ent->client && !(ent->flags & (FL_BOT | FL_BOTCLIENT));
}

static bool ARS_ScrapInHand(edict_t *ent)
{
    gclient_t *cl = ent->client;

    return ARS_ScrapOwns(ent) && ent->health > 0 && !ent->deadflag && cl->pers.weapon && !cl->newweapon &&
           !Q_stricmp(cl->pers.weapon->pickup_name, "Prox Launcher") &&
           (cl->weaponstate == WEAPON_READY || cl->weaponstate == WEAPON_FIRING);
}

// p_weapon.c Weapon_ProxLauncher, before it looks at the fire button.
void ARS_ScrapThink(edict_t *ent)
{
    ars_scrap_t *r = ARS_Sc(ent);
    gclient_t *cl = ent->client;

    if (!r || !ARS_ScrapOwns(ent))
        return;
    if ((cl->buttons | cl->latched_buttons) & BUTTON_ATTACK)
        r->attack = true;
    cl->buttons &= ~BUTTON_ATTACK;
    cl->latched_buttons &= ~BUTTON_ATTACK;
}

static bool ARS_ScrapHas(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Shells");

    return ((int)dmflags->value & DF_INFINITE_AMMO) || !it || ent->client->pers.inventory[ITEM_INDEX(it)] >= n;
}

static bool ARS_ScrapPay(edict_t *ent, int n)
{
    const gitem_t *it = FindItem("Shells");

    if (!ARS_ScrapHas(ent, n))
        return false;
    if (!((int)dmflags->value & DF_INFINITE_AMMO) && it)
        ent->client->pers.inventory[ITEM_INDEX(it)] -= n;
    return true;
}

static void ARS_ScrapSparks(vec3_t pos, const vec3_t dir)
{
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_SPARKS);    // the stock orange sparks: the key's colour
    gi.WritePosition(pos);
    gi.WriteDir(dir ? dir : vec3_origin);
    gi.multicast(pos, MULTICAST_PVS);
}

// Whose damage a shard or slug does: who holds it now (the shooter until its first bounce, or
// whoever turned it with a blade), else who fired it.
static edict_t *ARS_ScrapBy(edict_t *self)
{
    edict_t *by = self->owner ? self->owner : self->activator;

    return (by && by->inuse) ? by : world;
}

// One shard.  `owner` set = it cannot touch that player (a fresh shot); NULL = it can hurt anybody,
// its shooter `by` too, at half if it came from a slug (`slug`).
static void ARS_Shard(edict_t *by, edict_t *owner, vec3_t origin, vec3_t dir, float speed, int damage, int contacts, bool slug)
{
    edict_t *s = G_Spawn();

    s->classname = "ars_shard";
    s->owner = owner;
    s->activator = by;
    s->movetype = MOVETYPE_BOUNCE;
    s->gravity = SHARD_GRAVITY;
    s->clipmask = MASK_SHOT;        // with the solid and the touch, what the blades know a shot by
    s->solid = SOLID_BBOX;
    s->s.modelindex = gi.modelindex(SHARD_MODEL);
    s->s.effects = EF_BLASTER;      // an orange glow and a trail of sparks: hot metal
    s->s.renderfx = RF_FULLBRIGHT;
    s->dmg = damage;
    s->count = contacts;
    s->style = slug;
    VectorCopy(origin, s->s.origin);
    VectorCopy(origin, s->s.old_origin);
    VectorScale(dir, speed, s->velocity);
    vectoangles(dir, s->s.angles);
    VectorSet(s->avelocity, crandom() * 600, crandom() * 600, crandom() * 600);
    s->touch = ars_shard_touch;
    s->think = G_FreeEdict;
    s->nextthink = level.framenum + SHARD_LIFE;
    gi.linkentity(s);
}

void ars_shard_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    int dmg;

    if (other == self->owner || (other->classname && !strcmp(other->classname, "ars_shard")))
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        G_FreeEdict(self);
        return;
    }
    if (other->takedamage) {
        dmg = self->dmg;
        if (self->style && !self->owner && other == self->activator)
            dmg /= 2;       // the shooter's own slug
        T_Damage(other, self, ARS_ScrapBy(self), self->velocity, self->s.origin, plane ? plane->normal : vec3_origin,
                 dmg, 2, 0, MOD_SSHOTGUN);
        G_FreeEdict(self);
        return;
    }
    ARS_ScrapSparks(self->s.origin, plane ? plane->normal : NULL);
    if (--self->count <= 0) {
        G_FreeEdict(self);
        return;
    }
    if (!(Q_rand() % 3))
        gi.sound(self, CHAN_AUTO, gi.soundindex(va(SCRAP_SOUND_RIC, 1 + Q_rand() % 3)), 1, ATTN_NORM, 0);
    self->dmg = self->dmg > SHARD_DAMAGE_1 ? SHARD_DAMAGE_1 : SHARD_DAMAGE_2;
    VectorScale(self->velocity, SHARD_KEEP, self->velocity);
    if (self->owner) {      // it has bounced: from here it can come back at whoever fired it
        self->activator = self->owner;
        self->owner = NULL;
    }
}

// The slug goes off as a shower: its shards leave downward in a cone, so a slug burst overhead rains
// on what is under it (they went in every direction at first, which was only clutter).  Against a
// surface the ones that would go into it leave it instead, so a slug that lands throws them up and
// they come down around it.  `hit` = it burst on a player: fewer shards, and they are all theirs.
static void ARS_SlugBurst(edict_t *self, cplane_t *plane, bool hit)
{
    edict_t *by = ARS_ScrapBy(self);
    vec3_t pos, dir;
    float d;
    int i;

    VectorCopy(self->s.origin, pos);
    if (plane)
        VectorMA(pos, 8, plane->normal, pos);
    gi.WriteByte(svc_temp_entity);
    gi.WriteByte(TE_GRENADE_EXPLOSION);
    gi.WritePosition(pos);
    gi.multicast(pos, MULTICAST_PHS);
    gi.positioned_sound(pos, world, CHAN_AUTO, gi.soundindex(SCRAP_SOUND_BURST), 1, ATTN_NORM, 0);
    for (i = 0; i < (hit ? SLUG_SHARDS_HIT : SLUG_SHARDS); i++) {
        VectorSet(dir, crandom() * SLUG_CONE, crandom() * SLUG_CONE, -1);
        VectorNormalize(dir);
        if (plane && (d = DotProduct(dir, plane->normal)) < 0)
            VectorMA(dir, -2 * d, plane->normal, dir);
        // at different speeds, so they come down as a stream for a moment and not as one sheet
        ARS_Shard(by, NULL, pos, dir, SLUG_SHARD_SPEED * (0.6f + 0.8f * random()),
                  hit ? SHARD_DAMAGE_1 : SLUG_SHARD_DAMAGE, SHARD_CONTACTS - 1, true);
    }
    G_FreeEdict(self);
}

void ars_slug_touch(edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf)
{
    if (other == self->owner || (other->classname && !strcmp(other->classname, "ars_shard")))
        return;
    if (surf && (surf->flags & SURF_SKY)) {
        G_FreeEdict(self);
        return;
    }
    if (other->takedamage)
        T_Damage(other, self, ARS_ScrapBy(self), self->velocity, self->s.origin, plane ? plane->normal : vec3_origin,
                 SLUG_DAMAGE, 20, 0, MOD_SSHOTGUN);
    ARS_SlugBurst(self, other->takedamage ? NULL : plane, other->takedamage != 0);
}

void ars_slug_think(edict_t *self)
{
    ARS_SlugBurst(self, NULL, false);
}

static bool ARS_SlugLive(edict_t *ent, edict_t *s)
{
    return s && s->inuse && s->activator == ent && s->classname && !strcmp(s->classname, "ars_slug");
}

static void ARS_ScrapFlash(edict_t *ent, vec3_t eye, int kick)
{
    gi.WriteByte(svc_muzzleflash);
    gi.WriteShort(ent - g_edicts);
    gi.WriteByte(MZ_SSHOTGUN | (ent->client->silencer_shots ? MZ_SILENCED : 0));
    gi.multicast(ent->s.origin, MULTICAST_PVS);
    ent->client->kick_angles[0] = kick;
    PlayerNoise(ent, eye, PNOISE_WEAPON);
}

// Once a server frame for each person.
void ARS_ScrapFrame(edict_t *ent)
{
    ars_scrap_t *r = ARS_Sc(ent);
    gclient_t *cl;
    vec3_t forward, right, up, eye, start, dir;
    bool attack, use, press, dry = false;
    trace_t tr;
    edict_t *s;
    int i;

    if (!r)
        return;
    cl = ent->client;
    attack = r->attack;
    r->attack = false;
    use = (cl->buttons & BUTTON_USE) != 0;
    press = use && !r->use_was;
    r->use_was = use;
    if (!ARS_SlugLive(ent, r->slug))
        r->slug = NULL;
    if (level.intermission_framenum || !ARS_ScrapInHand(ent))
        return;
    AngleVectors(cl->v_angle, forward, right, up);
    VectorCopy(ent->s.origin, eye);
    eye[2] += ent->viewheight;
    VectorMA(eye, 12, forward, start);
    VectorMA(start, -6, up, start);
    tr = gi.trace(eye, NULL, NULL, start, ent, MASK_SHOT);
    VectorCopy(tr.endpos, start);   // against a wall or a player: they leave from in front of it

    if (press && r->slug) {
        ARS_SlugBurst(r->slug, NULL, false);    // the second press: it goes off where it is
        r->slug = NULL;
    } else if (attack && level.framenum >= r->next) {
        if (ARS_ScrapPay(ent, SCRAP_SHELLS)) {
            r->next = level.framenum + SCRAP_PUMP;
            for (i = 0; i < SHARD_COUNT; i++) {
                VectorMA(forward, crandom() * SHARD_HSPREAD / 8192.0f, right, dir);
                VectorMA(dir, crandom() * SHARD_VSPREAD / 8192.0f, up, dir);
                VectorNormalize(dir);
                ARS_Shard(ent, ent, start, dir, SHARD_SPEED * (0.9f + 0.2f * random()), SHARD_DAMAGE, SHARD_CONTACTS, false);
            }
            ARS_ScrapFlash(ent, eye, -4);
            gi.sound(ent, CHAN_AUTO, gi.soundindex(SCRAP_SOUND_FIRE), 1, ATTN_NORM, 0);
        } else
            dry = true;
    } else if (press && level.framenum >= r->next) {
        if (ARS_ScrapPay(ent, SCRAP_SHELLS)) {
            r->next = level.framenum + SCRAP_PUMP;
            s = r->slug = G_Spawn();
            s->classname = "ars_slug";
            s->owner = ent;
            s->activator = ent;
            s->movetype = MOVETYPE_TOSS;
            s->gravity = SLUG_GRAVITY;
            s->clipmask = MASK_SHOT;
            s->solid = SOLID_BBOX;
                    s->s.modelindex = gi.modelindex(SLUG_MODEL);
            s->s.effects = EF_BLASTER | EF_GRENADE;     // glowing, and it smokes
            s->s.renderfx = RF_FULLBRIGHT;
            VectorCopy(start, s->s.origin);
            VectorCopy(start, s->s.old_origin);
            VectorScale(forward, SLUG_SPEED, s->velocity);
            VectorSet(s->avelocity, 300, 300, 300);
            s->touch = ars_slug_touch;
            s->think = ars_slug_think;
            s->nextthink = level.framenum + SLUG_LIFE;
            gi.linkentity(s);
            gi.sound(ent, CHAN_WEAPON, gi.soundindex(SCRAP_SOUND_SLUG), 1, ATTN_NORM, 0);
            cl->kick_angles[0] = -3;
            PlayerNoise(ent, eye, PNOISE_WEAPON);
        } else
            dry = true;
    }
    if (dry && level.framenum >= r->dry_next) {
        gi.sound(ent, CHAN_ITEM, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
        r->dry_next = level.framenum + 10;
    }
}

// The gauge: the pump coming ready; SLAG while a slug is out, waiting for the second press.
int ARS_ScrapGauge(edict_t *ent, const char **label)
{
    ars_scrap_t *r = ARS_Sc(ent);
    int left;

    if (!r || !ARS_ScrapInHand(ent))
        return -1;
    left = r->next - level.framenum;
    *label = ARS_SlugLive(ent, r->slug) ? "SLAG" : "PUMP";
    return left <= 0 ? 10 : 10 - (left * 10 + SCRAP_PUMP - 1) / SCRAP_PUMP;
}

bool ARS_ScrapAmmo(edict_t *ent)
{
    return ARS_ScrapHas(ent, SCRAP_SHELLS);
}

void ARS_ScrapPrecache(void)
{
    if (ARS_Enabled() && ARS_GunOn("scrapper")) {
        gi.modelindex(SHARD_MODEL);
        gi.modelindex(SLUG_MODEL);
        gi.soundindex(SCRAP_SOUND_FIRE);
        gi.soundindex(SCRAP_SOUND_SLUG);
        gi.soundindex(SCRAP_SOUND_BURST);
        gi.soundindex("arsenal/scrapper_ric1.wav");
        gi.soundindex("arsenal/scrapper_ric2.wav");
        gi.soundindex("arsenal/scrapper_ric3.wav");
    }
}

// A player leaves or starts a new life.  A slug in flight stays and bursts by itself.
void ARS_ScrapClear(edict_t *ent)
{
    ars_scrap_t *r = ARS_Sc(ent);

    if (r)
        memset(r, 0, sizeof(*r));
}
