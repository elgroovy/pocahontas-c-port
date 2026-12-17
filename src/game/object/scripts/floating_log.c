/* The floating logs of level 1 (ROM 0x44D30..0x45540): a rolling log the player can ride. Spawn entry points 0x44D30 (reset) and 0x44D36 (spawn), group
 * template 0x44E06 -> child template 0x44E74 -> state templates 0x44ED6 (idle on the water), 0x45036 (airborne / falling), 0x451BC (floating), 0x4526A,
 * 0x452A4 (carried, rolling), 0x4535E (ridden). The generated state data (player/player_states_data.c) holds the controllers and the decoded start of the init
 * and state scripts; the tails are ported here. Owner fields: see OwnerState.log_*. Sounds are only played when sound is on; looping sound commands (audio op 12)
 * are not ported yet (audio comes last). */
#include <stdio.h>
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/world.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "collision/surface.h"
#include "player/player.h"
#include "core/frame_task.h"
#include "audio_ctl.h"
#include "level/trigger_lines.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    TPL_LOG_GROUP = 0x44E06, TPL_TIMER = 0x44EC4, TPL_CAMERA = 0x44F94, TPL_BOULDER = 0x4500A, TPL_SURFACE = 0x4501E,
    ROM_START_INIT = 0x44EA8, ROM_IDLE_INIT = 0x44EF0, ROM_IDLE_STATE = 0x44FA2, ROM_AIR_INIT = 0x45114, ROM_AIR_STATE = 0x4515C,
    ROM_FLOAT_INIT = 0x45242, ROM_FLOAT_STATE = 0x45256, ROM_B_INIT = 0x4529C, ROM_CARRIED_INIT = 0x4530C, ROM_CARRIED_STATE = 0x4531E,
    ROM_RIDDEN_INIT = 0x453BE, ROM_RIDDEN_STATE = 0x453C4, ROM_HELPER_RIDER = 0x450AE, ROM_HELPER_SPLASH = 0x45080, ROM_HELPER_STOP = 0x452FE, ROM_HELPER_DIRECTION = 0x45522,
    LOG_CHARACTER_PLAYER_LAYER = 0xE0, CHARACTER_LOG = 0x80, RIDE_HANDOVER_FRAMES = 0x3C, ROLL_SOUND_THRESHOLD = 0x2000,
    GRAVITY = 0x3333, FALL_SPEED = 0x60000, AIR_FRICTION = 0x222, WATER_FRICTION = 0x500, DEATH_X = 0x1E50,
    EV_ACTOR_GROUNDED = 0x8000, SURFACE_HOLD_PRIORITY = 0x3E8, ROM_LOG_SURFACE_CALLBACK = 0x44E56,
    SOUND_ROLL = 0x27, SOUND_RIDE = 0x26, SOUND_SPLASH = 0x25, EVENT_BIT_LANDED = 0x19, GROUP_BIT_FLOAT = 8, GROUP_BIT_NONE = 0x8000
};
#define LOG_HULL -16, -32, 16, 0

/* plays a sound effect when effects are on (-0x6E24) */
static void play(uint8_t id) { if (gs.sfx_enabled) audio_effect_play(id); }

/* ---- spawning (ROM 0x44D30 / 0x44D36) ---- */
void floating_log_reset(void) { gs.log_counter = 0xFF; }

/* d0/d1 = position, d2 = flags (bit 0: starts ridden, 0x9800: attribute bits), d4..d7 = limits (left, right, saved left, saved right) */
/* ROM 0x44D36 */
void floating_log_spawn(int16_t x, int16_t y, uint16_t flags, int16_t left, int16_t right, int16_t saved_left, int16_t saved_right) {
    Object *group; OwnerState *o;
    gs.log_fell_off = 0;
    group = world_spawn(TPL_LOG_GROUP);
    if (!group) return;
    o = group->data.container.actor;
    o->log_behind_scenery = 0;
    if (flags & 1) { o->log_behind_scenery = 0xFF; o->layer = LOG_CHARACTER_PLAYER_LAYER; }
    o->base_attr |= (uint16_t)(flags & 0x9800);
    o->x = (int32_t)((uint32_t)(uint16_t)x << 16); o->y = (int32_t)((uint32_t)(uint16_t)y << 16);
    o->log_limit_left = left; o->log_limit_right = right; o->log_saved_left = saved_left; o->log_saved_right = saved_right;
}

/* ROM 0x44DC6: the same log, created in a sub-list (children of a view region gate) */
Object *floating_log_spawn_in(Object **list, int16_t x, int16_t y, uint16_t flags, int16_t left, int16_t right, int16_t saved_left, int16_t saved_right) {
    Object *group = object_spawn_to_list(TPL_LOG_GROUP, list, world_owner()); OwnerState *o;
    (void)flags;
    if (!group) return 0;
    o = group->data.container.actor;
    o->cull_flags = OWNER_CULL_NEVER; o->log_behind_scenery = 0;
    o->x = (int32_t)((uint32_t)(uint16_t)x << 16); o->y = (int32_t)((uint32_t)(uint16_t)y << 16);
    o->log_limit_left = left; o->log_limit_right = right; o->log_saved_left = saved_left; o->log_saved_right = saved_right;
    return group;
}

/* ---- contact helpers shared by the hit responses of Pocahontas (ROM 0x37C8C) and Meeko (ROM 0x56CEC) ---- */
enum { ROM_LOG_RANGE_TABLE = 0x37EC0 };
/* the position long of an actor in world coordinates: high word + anchor (swap / add.w / swap), the fraction is kept */
/* actor x in the world as 16.16 */
int32_t owner_world_x_long(const OwnerState *a) {
    return (int32_t)(((uint32_t)(uint16_t)((int16_t)(a->x >> 16) + a->anchor->x) << 16) | ((uint32_t)a->x & 0xFFFF));
}
/* the x range around the log in which it cannot be pushed: its position plus the pair of words the table holds for its kind (character id - 0x80) */
/* ROM table 0x37EC0 */
void floating_log_contact_range(const OwnerState *log, int32_t *log_x, int32_t *lo, int32_t *hi) {
    unsigned idx = ((unsigned)log->character_id - 0x80u) & 0xFFFFu; int32_t x = owner_world_x_long(log);
    int16_t wlo = (int16_t)rom16(ROM_LOG_RANGE_TABLE + idx * 4), whi = (int16_t)rom16(ROM_LOG_RANGE_TABLE + idx * 4 + 2);
    *log_x = x;
    *lo = (int32_t)(((uint32_t)(uint16_t)((int16_t)(x >> 16) + wlo) << 16) | ((uint32_t)x & 0xFFFF));
    *hi = (int32_t)(((uint32_t)(uint16_t)((int16_t)(x >> 16) + whi) << 16) | ((uint32_t)x & 0xFFFF));
}

/* ---- surface callback 0x44E56 (the log's surface parameter): while the actor that attached stands on it the log carries an event ---- */
typedef struct SurfaceHoldTask { FrameTask base; OwnerState *target, *actor; uint32_t mask; } SurfaceHoldTask;
/* ROM 0x45654 (task of 0x4562A): the log keeps `mask` in its events while the actor is on the ground, then the task ends */
static void surface_hold_task(FrameTask *t) {
    SurfaceHoldTask *h = (SurfaceHoldTask *)t;
    if (h->actor->events & EV_ACTOR_GROUNDED) { h->target->events |= h->mask; return; }
    h->target->events &= ~h->mask;
    frame_task_unregister(t);
}
/* ROM 0x4562A: keeps `mask` in the target's events for as long as the actor stands on the surface */
void floating_log_surface_hold(OwnerState *target, OwnerState *actor, uint32_t mask) {
    SurfaceHoldTask *h = (SurfaceHoldTask *)frame_task_register(sizeof *h, SURFACE_HOLD_PRIORITY, surface_hold_task);
    if (h) { h->target = target; h->actor = actor; h->mask = mask; }
}

static void log_surface_callback(Surface *s, OwnerState *actor) { floating_log_surface_hold(s->owner, actor, EV(0, 2)); }   /* ROM 0x44E56 */

/* ---- shared parts ---- */
static void collide(OwnerState *o) { collision_move_actor(o, LOG_HULL); }      /* ROM 0x78F0A */

/* ROM 0x45506: remembers which way the log moves */
void floating_log_set_direction_flags(OwnerState *o) {
    if (o->vel_x) { if (o->vel_x > 0) o->log_moving_right = 1; else o->log_moving_left = 1; }
    o->log_last_velocity = o->vel_x;
}
/* ROM 0x45522 */
void floating_log_clear_direction_flag(OwnerState *o) {
    if (!o->log_last_velocity) return;
    if (o->log_last_velocity < 0) o->log_moving_right = 0; else o->log_moving_left = 0;
}
/* stops it at the end of its run */
static void end_stop(OwnerState *o, int16_t world_x, uint8_t *flag) {          /* the log reached the end of its water: stop it */
    o->x = (int32_t)((uint32_t)(uint16_t)world_x << 16); o->vel_x = 0; *flag = 0;      /* the ROM stores the world x as the relative x */
    gs.log_rolling = 0;
}
/* ROM 0x4543C: rolls the log: distance, rolling sound, boulder frame and the stops at both ends */
static void accumulate_x_velocity(OwnerState *o) {
    int32_t v = o->vel_x; uint32_t a = v < 0 ? (uint32_t)-v : (uint32_t)v;
    int16_t world_x;
    o->log_travel += v;
    if (a >= ROLL_SOUND_THRESHOLD) { if (!gs.log_rolling) { gs.log_rolling = 0xFF; play(SOUND_ROLL); } }
    else if (gs.log_rolling) gs.log_rolling = 0;                                  /* + audio op 12 (stop the looping sound) */
    if (o->log_sprite && o->log_frames) {
        uint16_t turn = (uint16_t)((uint16_t)(o->log_travel >> 16) >> 2);
        o->log_sprite->data.sprite_actor.frame_request = (uint16_t)(turn % o->log_frames);
    }
    world_x = (int16_t)((o->x >> 16) + o->anchor->x);
    if (world_x < o->log_limit_left) { end_stop(o, world_x, &o->log_moving_right); }
    if (world_x > o->log_limit_right) { end_stop(o, world_x, &o->log_moving_left); }
}

/* ---- template 0x44E74: start ---- */
/* ROM 0x44EA8: log start init: not ridden yet, starts the timer */
static void start_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->log_riding = 0;
    container_spawn_in_list_a(self, TPL_TIMER, o);
}

/* ---- template 0x44ED6: idle (hands out the character id, builds the roller) ---- */
/* ROM 0x44EF0: log idle init: gives the log its own character id, spawns the camera helper and the boulder sprite, both roll directions open */
static void idle_init(Object *self, Object **link, OwnerState *o) {
    Object *sprite;
    (void)link;
    o->log_riding = 0; o->state_id = 0; o->character_id = CHARACTER_LOG;
    o->log_character = gs.log_counter; gs.log_counter--;
    container_spawn_in_list_a(self, TPL_CAMERA, o);
    sprite = container_spawn_in_list_a(self, TPL_BOULDER, o);
    if (sprite) {
        SpriteActorData *a = &sprite->data.sprite_actor;
        a->timer = 0; a->frame_request = 0;
        o->log_sprite = sprite;
        o->log_frames = rom16(a->anim);
    }
    o->log_moving_right = 1; o->log_moving_left = 1; o->log_last_velocity = 0;
    container_spawn_in_list_a(self, TPL_SURFACE, o);
    collision_actor_attach_below(o);                                                 /* ROM 0x5DE30 */
    audio_sound_stop(0x27);                          /* stops the rolling sound */
    gs.log_rolling = 0;
}
/* ROM 0x44FA2: while the log is under the player's cliff, the actor kept in meeko_actor is drawn behind the foreground */
static void idle_state(Object *self, Object **link, OwnerState *o) {
    OwnerState *a = gs.meeko_actor;
    int16_t x, y;
    (void)self; (void)link;
    if (!o->log_behind_scenery || !a) return;
    x = (int16_t)((a->x >> 16) + a->anchor->x);
    if ((uint16_t)(o->x >> 16) >= 0xA52) {
        if (x >= 0xA38) return;
        a->base_attr &= 0x7FFF; o->log_behind_scenery = 0; return;
    }
    if (x > 0xA00 && x < 0xA80) {
        y = (int16_t)((a->y >> 16) + a->anchor->y);
        if (y < 0x3F0 && y > 0x368 && x >= 0xA20) return;
    }
    a->base_attr &= 0x7FFF;
}

/* ---- template 0x45036: airborne ---- */
/* ROM 0x45114: airborne log init: never culled; a ridden log takes over the pad and restores its saved limits */
static void air_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    if (o->log_riding) {
        o->log_saved_character = gs.player_character_id;
        o->character_id = o->log_character; gs.player_character_id = o->character_id;
        o->log_limit_left = o->log_saved_left; o->log_limit_right = o->log_saved_right;
    }
}
/* friction toward zero */
static void approach_zero(OwnerState *o, int32_t step) {
    if (o->vel_x > 0) { o->vel_x -= step; if (o->vel_x < 0) o->vel_x = 0; }
    else if (o->vel_x < 0) { o->vel_x += step; if (o->vel_x > 0) o->vel_x = 0; }
}
/* ROM 0x4515C: airborne log: falls, brakes horizontally, checks the landing line and the death position */
static void air_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    approach_zero(o, AIR_FRICTION);
    if ((int16_t)(o->x >> 16) > DEATH_X) gs.log_fell_off = 0xFF;
    player_trigger_line_find(o, EVENT_BIT_LANDED, 0);
    collide(o);
    accumulate_x_velocity(o);
}

/* ---- template 0x451BC / 0x4526A / 0x452A4 / 0x4535E ---- */
/* ROM 0x45242: floating log init: joins the floating collision group */
static void float_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->group_bit = GROUP_BIT_FLOAT; o->events &= 0xFFFCFFFBu; o->cull_flags = 0;
}
/* ROM 0x45256: floating log: moves, raises event 1.5 while it drifts */
static void float_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    collide(o);
    if (o->vel_x) o->events |= EV(1, 5);
}
/* ROM 0x4529C: log init: leaves every collision group */
static void b_init_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->group_bit = GROUP_BIT_NONE; }
/* ROM 0x4530C: carried log init: never culled, marked as ridden */
static void carried_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->cull_flags = OWNER_CULL_NEVER; o->state_id = 5; o->log_riding = 0xFF;
}
/* ROM 0x4531E: carried log: moves with water friction and tracks its direction */
static void carried_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    collide(o); accumulate_x_velocity(o); floating_log_set_direction_flags(o);
    if (!o->vel_x) o->events &= ~(uint32_t)EV(1, 5);
    approach_zero(o, WATER_FRICTION);
}
/* ROM 0x453BE: ridden log init: marked as ridden */
static void ridden_init_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->log_riding = 0xFF; }
/* ROM 0x453C4: ridden log: moves and tracks its direction */
static void ridden_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    collide(o); accumulate_x_velocity(o); floating_log_set_direction_flags(o);
}


/* ---- the pushable block of group 0x4486A (spawned by 0x44846; character id 0x85): templates 0x44966, 0x4499A, 0x44A20, 0x44B84, 0x44C1E ---- */
enum {
    CHARACTER_BLOCK = 0x85, TPL_BLOCK_SPRITE_HELD = 0x44D1C, ROM_BLOCK_SURFACE_CALLBACK = 0x44894, EVENT_BIT_BLOCK_LINE = 0x18, SOUND_BLOCK_STOP = 0x9F,
    BLOCK_FRICTION = 0x1000, BLOCK_SURFACE_PRIORITY = 0x3E8
};
static void block_init_character(Object *self, Object **link, OwnerState *o) {                       /* ROM 0x44980 */
    (void)self; (void)link;
    o->character_id = CHARACTER_BLOCK;
    o->log_moving_right = 1; o->log_moving_left = 1;
}
static void block_init_sprite(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x44A70: the sprite just spawned shows frame 0 */
    Object *sprite = self->data.container.list_a;
    (void)link;
    sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 0;
    o->log_sprite = sprite;
    o->vel_y = 0;
}
static void block_state_slide(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x44A8A */
    (void)self; (void)link;
    approach_zero(o, BLOCK_FRICTION);
    collide(o);
}
static void block_state_fall(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x44BDE */
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    collide(o);
    { uint32_t line = player_trigger_line_find(o, EVENT_BIT_BLOCK_LINE, 0); if (line) o->block_line = line; }
}
static void block_init_pushed(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x44C9A */
    Object *sprite; int16_t x; uint32_t line;
    (void)link;
    if (gs.sfx_enabled) audio_effect_play(SOUND_BLOCK_STOP);
    sprite = container_spawn_in_list_a(self, TPL_BLOCK_SPRITE_HELD, o);
    sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 0;
    o->log_sprite = sprite;
    line = o->block_line;
    /* ROM 0x44CE4: add.w adds the integer part of the velocity to the fraction word of x, so the compared high word is the position itself */
    x = (int16_t)(o->x >> 16);
    if (x <= (int16_t)trigger_lines_u16(line))      { o->vel_x = 0; o->events |= EV(1, 0); }
    if (x >= (int16_t)trigger_lines_u16(line + 4))  { o->vel_x = 0; o->events |= EV(1, 0); }
}
static void block_state_pushed(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x44D0E */
    (void)self; (void)link;
    collide(o); floating_log_set_direction_flags(o);
}
/* surface callback 0x44894: while the actor stands on the block its sprite shows frame 1 (ROM task 0x448D2) */
typedef struct BlockWatchTask { FrameTask base; OwnerState *block, *actor; } BlockWatchTask;
/* ROM 0x4486A: frame task of the pushable block: shows frame 1 while the actor stands on it */
static void block_watch_task(FrameTask *t) {
    BlockWatchTask *w = (BlockWatchTask *)t;
    Object *sprite = w->block->log_sprite;
    if (w->actor->events & EV_ACTOR_GROUNDED) { sprite->data.sprite_actor.frame_request = 1; return; }
    sprite->data.sprite_actor.frame_request = 0;
    frame_task_unregister(t);
}
/* ROM 0x4486A: surface callback of the block: starts the watch task */
static void block_surface_callback(Surface *s, OwnerState *actor) {
    BlockWatchTask *w = (BlockWatchTask *)frame_task_register(sizeof *w, BLOCK_SURFACE_PRIORITY, block_watch_task);
    w->block = s->owner; w->actor = actor;
}

/* ---- helpers called from the controllers ---- */
typedef struct HandoverTask { FrameTask base; OwnerState *owner; uint8_t character; } HandoverTask;
/* ROM 0x45140: a moment after the rider left the log the camera character goes back to the one that was shown before */
static void handover_task(FrameTask *t) {
    HandoverTask *h = (HandoverTask *)t;
    if (t->timer) return;
    h->owner->character_id = CHARACTER_LOG;
    gs.player_character_id = h->character;
    frame_task_unregister(t);
}
static void helper_rider_left(Object *self, Object **link, OwnerState *o) {         /* ROM 0x450AE */
    (void)self; (void)link;
    if (o->log_riding) {
        HandoverTask *h;
        o->log_riding = 0;
        h = (HandoverTask *)frame_task_register(sizeof *h, 0x8000, handover_task);
        h->owner = o; h->character = o->log_saved_character; h->base.timer = RIDE_HANDOVER_FRAMES;
    }
    play(SOUND_RIDE);
}
static void helper_splash(Object *self, Object **link, OwnerState *o) {              /* ROM 0x45080 */
    (void)self; (void)link; (void)o;
    effect_splash_spawn(gs.actor_origin_x, gs.actor_origin_y);
    play(SOUND_SPLASH);
}
static void helper_stop(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->vel_x = 0; floating_log_clear_direction_flag(o); }    /* ROM 0x452FE */
static void helper_direction(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; floating_log_clear_direction_flag(o); }              /* ROM 0x45522 */

/* ---- the second log (group 0x4AE82, templates 0x4AF1E .. 0x4B3E2): it lies dry until the first log is pushed into its place; then
 * the water line rises and floats it, and it can be ridden on in the same way ---- */
enum {
    CHARACTER_SECOND_LOG = 0x85, TPL_SECOND_SPRITE_A = 0x4B03A, TPL_SECOND_SURFACE = 0x4B09A, TPL_SECOND_SPRITE_B = 0x4B1D6,
    TPL_SECOND_SPRITE_C = 0x4B2E0, TPL_SECOND_SPRITE_D = 0x4B3CE, TPL_SECOND_SPRITE_E = 0x4B4DC, TPL_SECOND_SPRITE_F = 0x4B4F0,
    TPL_SECOND_DRY = 0x4AF6A, TPL_SECOND_STEPPED = 0x4B04E, TPL_SECOND_DRIFT = 0x4B0E2, TPL_SECOND_FLOAT = 0x4B1EA, TPL_SECOND_PUSHED = 0x4B2F4,
    ROM_SECOND_SURFACE_CALLBACK = 0x4AEAC, SOUND_SECOND_PUSH = 0x9F, SECOND_DRY_LEVEL = 0x4CA, SECOND_FLOOD_LEVEL = 0x451,
    SECOND_LINE_OFFSET = 7, DAM_X = 0x1206, SECOND_FRICTION = 0xCCC, SECOND_SPRING_FRICTION = 0x5555
};

static void restart_log_sprite(Object *self, uint32_t tpl, OwnerState *o) {
    Object *sprite = container_spawn_in_list_a(self, tpl, o);
    if (sprite) { sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 0; o->log_sprite = sprite; }
}

typedef struct FloodTask { FrameTask base; OwnerState *first; int16_t push, distance; } FloodTask;
/* ROM 0x4B5CC: steers the first log, from where she got off it, to its resting place under the second one */
static void flood_task(FrameTask *t) {
    FloodTask *f = (FloodTask *)t;
    OwnerState *log = f->first;
    int16_t x = (int16_t)((int16_t)(log->x >> 16) - DAM_X);
    int32_t before;
    if (!f->push) {
        if (!(log->events & EV_ACTOR_GROUNDED)) return;
        f->push = (int16_t)(log->vel_x >> 4);
        f->distance = x;
        return;
    }
    before = log->vel_x;
    if (f->distance) log->vel_x = (int32_t)(int16_t)((int16_t)(x * 16) / f->distance) * f->push * 4;
    if (!before) frame_task_unregister(t);
}

/* ROM 0x4B504: while the water is low, starts the flood when the first log comes to the dam; afterwards keeps the line at flood height */
static void second_log_water(OwnerState *o) {
    if (o->water_level == SECOND_DRY_LEVEL) {
        const OwnerState *first = o->parent_actor;
        int16_t y = (int16_t)(first->y >> 16), x = (int16_t)((int16_t)(first->x >> 16) + first->anchor->x);
        FloodTask *f;
        if (y < 0x4E0 || y >= 0x500 || x < 0x119D || x >= 0x1275) return;
        o->water_level--;
        f = (FloodTask *)frame_task_register(sizeof *f, 0x1000, flood_task);
        f->first = o->parent_actor; f->push = 0; f->distance = 0;
        return;
    }
    /* the ROM also steps an animation counter here whose value it never uses */
    if ((int16_t)o->water_level < SECOND_FLOOD_LEVEL) return;
    o->water_level = SECOND_FLOOD_LEVEL;
    if (o->block_line) trigger_lines_set_u16(o->block_line + 2, (uint16_t)(o->water_level + SECOND_LINE_OFFSET));
}

/* true when (x, y) is in the area where the second log takes notice of the water */
static int in_flood_area(int16_t x, int16_t y) {
    int16_t dx = (int16_t)(x - 0x119D), dy = (int16_t)(y - 0x44D);
    return dx >= 0 && dy >= 0 && dx < 0xC8 && dy < 0xB3;
}

static void second_nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }   /* ROM 0x4B066 */

static void second_start_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4AF3E */
    (void)self; (void)link;
    o->character_id = CHARACTER_SECOND_LOG;
    o->cull_flags = OWNER_CULL_NEVER;
    o->water_level = SECOND_DRY_LEVEL;
    o->log_moving_right = 1; o->log_moving_left = 0;
}
static void second_dry_ctrl(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x4AF82 */
    (void)link;
    if (o->events & EV(2, 7)) { o->initial_frame = 0; container_enter_template(self, TPL_SECOND_FLOAT, o); }
    else if (o->events & EV(0, 0)) { o->initial_frame = 0; container_enter_template(self, TPL_SECOND_STEPPED, o); }
}
static void second_dry_init(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x4AFB6 */
    (void)link;
    restart_log_sprite(self, TPL_SECOND_SPRITE_A, o);
    o->events &= 0xFFFDFFFBu;
}
static void second_dry_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x4AFDC */
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    collide(o);
    if (in_flood_area(gs.actor_origin_x, gs.actor_origin_y) && gs.actor_origin_y >= (int16_t)(o->water_level + SECOND_LINE_OFFSET))
        o->events |= EV(0, 0);
    second_log_water(o);
}
static void second_stepped_init(Object *self, Object **link, OwnerState *o) {                        /* ROM 0x4B068 */
    (void)link;
    o->vel_y = 0;
    container_spawn_in_list_a(self, TPL_SECOND_SURFACE, o);                  /* the surface object makes this actor its owner */
    o->target_groups &= 0xFFFE;
}
static void second_drift_ctrl(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4B0FA */
    (void)link;
    if (o->events & EV(3, 2)) { o->initial_frame = 0; container_enter_template(self, 0x4B3E2, o); }
}
static void second_drift_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4B116 */
    (void)link;
    o->layer = 0x76;
    o->state_id = 1;
    restart_log_sprite(self, TPL_SECOND_SPRITE_B, o);
    o->log_moving_right = 0; o->log_moving_left = 0;
}
/* ROM 0x4B154: floating free: drifts back to the range 0x1202..0x120A and rises to the water line */
static void second_drift_state(Object *self, Object **link, OwnerState *o) {
    int16_t top = (int16_t)(o->water_level + SECOND_LINE_OFFSET);
    (void)self; (void)link;
    if (gs.actor_origin_x < 0x1202) { if (o->vel_x <= 0) o->vel_x = 1; }
    else if (gs.actor_origin_x > 0x120A) { if (o->vel_x >= 0) o->vel_x = -1; }
    else approach_zero(o, SECOND_SPRING_FRICTION);
    o->vel_y = -1;
    o->events &= ~(uint32_t)EV(2, 7);
    if (top < (int16_t)(o->y >> 16)) o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | ((uint32_t)(uint16_t)top << 16));
    o->x += o->vel_x;
    o->y += o->vel_y;
    second_log_water(o);
}
static void second_float_ctrl(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4B202 */
    uint32_t next = 0;
    (void)link;
    if (!(o->events & EV(2, 7))) next = TPL_SECOND_DRY;
    else if (o->events & EV(3, 2)) next = 0x4B3E2;
    else if (o->events & EV(0, 0)) next = TPL_SECOND_STEPPED;
    else if (o->events & EV(1, 5)) next = TPL_SECOND_PUSHED;
    if (next) { o->initial_frame = 0; container_enter_template(self, next, o); }
}
static void second_float_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4B26A */
    (void)link;
    o->state_id = 1;
    restart_log_sprite(self, TPL_SECOND_SPRITE_C, o);
    o->events &= 0xFFFDFFFBu;
}
static void second_float_state(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x4B296 */
    int16_t x = (int16_t)(o->x >> 16), y = (int16_t)(o->y >> 16);
    (void)self; (void)link;
    if (in_flood_area(x, y) && y >= (int16_t)(o->water_level + SECOND_LINE_OFFSET)) o->events |= EV(0, 0);
    second_log_water(o);
    if (o->vel_x) o->events |= EV(1, 5);
}
static void second_pushed_ctrl(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x4B30C */
    (void)link;
    if (!(o->events & EV(2, 7))) { o->initial_frame = 0; container_enter_template(self, TPL_SECOND_DRY, o); }
    else if (!(o->events & EV(1, 5))) { o->initial_frame = 0; container_enter_template(self, TPL_SECOND_FLOAT, o); }
    else if (o->events & EV(1, 0)) floating_log_clear_direction_flag(o);
}
static void second_pushed_init(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x4B350 */
    (void)link;
    o->state_id = 5;
    play(SOUND_SECOND_PUSH);
    restart_log_sprite(self, TPL_SECOND_SPRITE_D, o);
}
static void second_pushed_state(Object *self, Object **link, OwnerState *o) {                        /* ROM 0x4B38E */
    (void)self; (void)link;
    collide(o);
    floating_log_set_direction_flags(o);
    second_log_water(o);
    if (!o->vel_x) o->events &= ~(uint32_t)EV(1, 5);
    approach_zero(o, SECOND_FRICTION);
}
static void second_ridden_ctrl(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x4B3FA */
    (void)link;
    if (!(o->events & 0x1008000u)) container_enter_template(self, TPL_SECOND_DRY, o);
    else if ((o->events & 0x8004u) == 0x8000u) container_enter_template(self, TPL_SECOND_FLOAT, o);
    else if ((o->events & 0x1000004u) == 0x1000000u) container_enter_template(self, TPL_SECOND_DRIFT, o);
    else if (o->events & EV(1, 0)) floating_log_clear_direction_flag(o);
}
static void second_ridden_init(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x4B45A */
    (void)link;
    o->state_id = 5;
    play(SOUND_SECOND_PUSH);
    restart_log_sprite(self, (o->events & 0x1000000u) ? TPL_SECOND_SPRITE_E : TPL_SECOND_SPRITE_F, o);
}
static void second_ridden_state(Object *self, Object **link, OwnerState *o) {                        /* ROM 0x4B4CA */
    (void)self; (void)link;
    collide(o);
    floating_log_set_direction_flags(o);
    second_log_water(o);
}

/* ---- template 0x44AC8 (unreached): a further figure of the push block ---- */
static void block_variant_ctrl(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x44AE0 */
    (void)link; if ((o->events & (EV(1, 2) | EV(1, 3))) == (EV(1, 2) | EV(1, 3))) { o->initial_frame = 0; container_enter_template(self, 0x4499A, o); }
}
static void block_variant_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x44B00 */
    (void)link;
    o->events &= ~(uint32_t)(EV(0, 1) | EV(1, 3));
    container_spawn_in_list_a(self, 0x44B70, o);
    container_spawn_in_list_a(self, 0x44B5E, o);
}

void objscripts_register_floating_log(void) {
    static const struct { uint32_t addr; ScriptFn fn; } second[] = {
        { 0x4AF3E, second_start_init }, { 0x4AF82, second_dry_ctrl }, { 0x4AFB6, second_dry_init }, { 0x4AFDC, second_dry_state },
        { 0x4B066, second_nothing }, { 0x4B068, second_stepped_init }, { 0x4B0FA, second_drift_ctrl }, { 0x4B116, second_drift_init },
        { 0x4B154, second_drift_state }, { 0x4B202, second_float_ctrl }, { 0x4B26A, second_float_init }, { 0x4B296, second_float_state },
        { 0x4B30C, second_pushed_ctrl }, { 0x4B350, second_pushed_init }, { 0x4B38E, second_pushed_state }, { 0x4B3FA, second_ridden_ctrl },
        { 0x4B45A, second_ridden_init }, { 0x4B4CA, second_ridden_state },
    };
    unsigned i;
    for (i = 0; i < sizeof second / sizeof second[0]; i++) script_register(second[i].addr, second[i].fn);
    surface_callback_register(ROM_SECOND_SURFACE_CALLBACK, block_surface_callback);    /* same watch task as the pushable block */
    surface_callback_register(ROM_LOG_SURFACE_CALLBACK, log_surface_callback);
    script_register(ROM_START_INIT, start_init_tail);
    script_register(ROM_IDLE_INIT, idle_init);
    script_register(0x44AE0, block_variant_ctrl); script_register(0x44B00, block_variant_init); script_register(0x44B34, block_state_slide);
    script_register(0x44980, block_init_character); script_register(0x44A70, block_init_sprite); script_register(0x44A8A, block_state_slide);
    script_register(0x44BDE, block_state_fall);     script_register(0x44C9A, block_init_pushed); script_register(0x44D0E, block_state_pushed);
    surface_callback_register(ROM_BLOCK_SURFACE_CALLBACK, block_surface_callback);
    script_register(ROM_IDLE_STATE, idle_state);
    script_register(ROM_AIR_INIT, air_init_tail);
    script_register(ROM_AIR_STATE, air_state);
    script_register(ROM_FLOAT_INIT, float_init_tail);
    script_register(ROM_FLOAT_STATE, float_state);
    script_register(ROM_B_INIT, b_init_tail);
    script_register(ROM_CARRIED_INIT, carried_init_tail);
    script_register(ROM_CARRIED_STATE, carried_state);
    script_register(ROM_RIDDEN_INIT, ridden_init_tail);
    script_register(ROM_RIDDEN_STATE, ridden_state);
    script_register(ROM_HELPER_RIDER, helper_rider_left);
    script_register(ROM_HELPER_SPLASH, helper_splash);
    script_register(ROM_HELPER_STOP, helper_stop);
    script_register(ROM_HELPER_DIRECTION, helper_direction);
}
