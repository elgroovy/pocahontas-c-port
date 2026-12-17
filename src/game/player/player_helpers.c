/* Helpers the player's state controllers call from their rules before entering the next template: the position fix-ups at the end of
 * climbs and crawls, the probes and speed changes at the end of hops, and the glide effect. Each one is registered under its ROM address. */
#include "player/player.h"
#include "object/script.h"
#include "object/world.h"
#include "collision/ground.h"
#include "object/owner_motion.h"
#include "game.h"

enum {
    GRAB_PROBE_HEIGHT = 0x28, GRAB_PROBE_DEPTH = 0x50, CLIMB_TOP_STEP_X = 0x11,
    VAULT_STEP_X = 0x2D, VAULT_PROBE_HEIGHT = 0x40,
    DROP_STEP_X = 0x1B, DROP_Y_LONG = 0x45, DROP_Y_SHORT = 0x47,
    TPL_WIND_GUIDE = 0x553C2, WIND_RUNNING_BIT = 1u << 28
};

/* actor origin from anchor and position */
static void sync_actor_origin(const OwnerState *o) {
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x);
    gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}
/* add.w to the pixel word of a 16.16 position */
/* adds pixels to the pixel word of a 16.16 position */
static void add_pixels(int32_t *pos, int16_t d) { *pos = (int32_t)((uint32_t)*pos + ((uint32_t)(uint16_t)d << 16)); }
/* true when facing left */
static int flipped(const OwnerState *o) { return (o->base_attr & OWNER_HFLIP) != 0; }

/* back to the grab point the ledge check saved (saved_position), `step` pixels forward, standing on the ground found there.
 * The original executes `illegal` when there is no ground. */
/* shared by the two climb ends: back to the grab point and onto the ground there */
static void stand_at_grab_point(OwnerState *o, int16_t step) {
    o->x = (int32_t)(((uint32_t)o->x & 0xFFFF) | (player.saved_position & 0xFFFF0000u));
    o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | (player.saved_position << 16));
    add_pixels(&o->x, flipped(o) ? (int16_t)-step : step);
    if (collision_actor_attach_ground(o, (int16_t)(o->x >> 16), (int16_t)((o->y >> 16) - GRAB_PROBE_HEIGHT), 1, GRAB_PROBE_DEPTH))
        sync_actor_origin(o);
}
static void climb_stand_up(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; stand_at_grab_point(o, 0); }          /* ROM 0x3A954 */
static void climb_top(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; stand_at_grab_point(o, CLIMB_TOP_STEP_X); } /* ROM 0x3AECE */

static void vault_land(Object *self, Object **link, OwnerState *o) {       /* ROM 0x3AA5A: forward and onto the ground or platform */
    (void)self; (void)link;
    add_pixels(&o->x, flipped(o) ? -VAULT_STEP_X : VAULT_STEP_X);
    if (collision_actor_attach_surface(o, (int16_t)(o->x >> 16), (int16_t)((o->y >> 16) - VAULT_PROBE_HEIGHT), VAULT_PROBE_HEIGHT))
        sync_actor_origin(o);
}

/* down from an edge: the position moves behind and below */
/* shared by the drops from an edge */
static void drop_down(OwnerState *o, int16_t down) {
    int16_t step = flipped(o) ? DROP_STEP_X : -DROP_STEP_X;
    add_pixels(&o->x, step); add_pixels(&o->y, down);
    gs.actor_origin_x = (int16_t)(gs.actor_origin_x + step); gs.actor_origin_y = (int16_t)(gs.actor_origin_y + down);
}
static void drop_long_and_camera(Object *self, Object **link, OwnerState *o) {       /* ROM 0x3BDEC */
    (void)self; (void)link; drop_down(o, DROP_Y_LONG); gs.camera_target_y = (int16_t)player.camera_offset_y;
}
static void drop_short_and_camera(Object *self, Object **link, OwnerState *o) {       /* ROM 0x3C57C */
    (void)self; (void)link; drop_down(o, DROP_Y_SHORT); gs.camera_target_y = (int16_t)player.camera_offset_y;
}
static void drop_short(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; drop_down(o, DROP_Y_SHORT); }             /* ROM 0x3C5AC */

static void step_back_twice(Object *self, Object **link, OwnerState *o) {  /* ROM 0x3BB1C */
    (void)self; (void)link; player_probe_move(o, -10, 0); player_probe_move(o, -13, 0);
}
static void step_5(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; player_probe_move(o, 5, 0); }              /* ROM 0x3DCB8 */
/* shared by the kicks: horizontal speed in the facing direction */
static void set_vel_x(OwnerState *o, int32_t v) { o->vel_x = flipped(o) ? -v : v; }
static void kick_fast(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; set_vel_x(o, 0x20000); }                   /* ROM 0x3E012 */
static void kick_slow(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; set_vel_x(o, 0x18000); }                   /* ROM 0x3E540 */
static void step_13_twice(Object *self, Object **link, OwnerState *o) {    /* ROM 0x3E45C, 0x3EA5C */
    (void)self; (void)link; player_probe_move(o, 13, 0); player_probe_move(o, 13, 0);
}
static void step_14_and_kick(Object *self, Object **link, OwnerState *o) {   /* ROM 0x3ED8A */
    (void)self; (void)link; player_probe_move(o, 14, 0); set_vel_x(o, 0x20000);
}
static void step_14_twice(Object *self, Object **link, OwnerState *o) {    /* ROM 0x3EE56 */
    (void)self; (void)link; player_probe_move(o, 14, 0); player_probe_move(o, 14, 0);
}
static void push_end_steps(Object *self, Object **link, OwnerState *o) {   /* ROM 0x3FC3E */
    (void)self; (void)link; player_probe_move(o, 15, 0); player_probe_move(o, 15, 0); player_probe_move(o, 12, 0);
}

/* ROM 0x5535A: starts the wind guide (spawn group 0x553C2) unless one is already running (bit 28 of -0x6B54) */
static void wind_guide_start(Object *self, Object **link, OwnerState *o) {
    Object *group;
    (void)self; (void)link; (void)o;
    if (gs.level_event_flags & WIND_RUNNING_BIT) return;
    group = world_spawn(TPL_WIND_GUIDE);
    if (!group) return;
    gs.wind_guide_actor = group->data.container.actor;
    gs.wind_guide_actor->events &= ~(uint32_t)(OWNER_EVENT_BYTE_BIT(1, 7) | OWNER_EVENT_BYTE_BIT(0, 0));
}

/* ROM 0x5538E (unreached): the same start, but with event (0, 0) set, which sends the leaves straight on to follow her */
static void wind_guide_start_following(Object *self, Object **link, OwnerState *o) {
    Object *group;
    (void)self; (void)link; (void)o;
    if (gs.level_event_flags & WIND_RUNNING_BIT) return;
    group = world_spawn(TPL_WIND_GUIDE);
    if (!group) return;
    gs.wind_guide_actor = group->data.container.actor;
    gs.wind_guide_actor->events &= ~(uint32_t)OWNER_EVENT_BYTE_BIT(1, 7);
    gs.wind_guide_actor->events |= OWNER_EVENT_BYTE_BIT(0, 0);
}

void objscripts_register_player_helpers(void) {
    static const struct { uint32_t addr; void (*fn)(Object *, Object **, OwnerState *); } helpers[] = {
        { 0x3A954, climb_stand_up }, { 0x3AA5A, vault_land }, { 0x3AECE, climb_top }, { 0x3BB1C, step_back_twice },
        { 0x3BDEC, drop_long_and_camera }, { 0x3C57C, drop_short_and_camera }, { 0x3C5AC, drop_short }, { 0x3DCB8, step_5 }, { 0x3E012, kick_fast },
        { 0x3E45C, step_13_twice }, { 0x3E540, kick_slow }, { 0x3EA5C, step_13_twice }, { 0x3ED8A, step_14_and_kick },
        { 0x3EE56, step_14_twice }, { 0x3FC3E, push_end_steps }, { 0x5535A, wind_guide_start }, { 0x5538E, wind_guide_start_following }
    };
    unsigned i;
    for (i = 0; i < sizeof helpers / sizeof helpers[0]; i++) script_register(helpers[i].addr, helpers[i].fn);
}
