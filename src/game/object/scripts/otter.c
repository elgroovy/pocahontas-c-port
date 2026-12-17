/* The otters of level 1 (view region gate 0x4FFEA, spawn group 0x50316, ROM 0x50372..0x50FE0). Each one runs a table of 12-byte steps
 * (ROM 0x50018 / 0x50194, owner +0x6E, index +0x72): a move to make or a routine to call, with two parameters. Once the boulder has
 * dropped into the water (gs.boulder_splashed) both tables are replaced by the next ones. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "level/trigger_lines.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "level/level_hints.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    STEPS_FIRST = 0x50018, STEPS_FIRST_AFTER = 0x500D0, STEPS_SECOND = 0x50194, STEPS_SECOND_AFTER = 0x5021C, STEP_BYTES = 12,
    TPL_START_TIMER = 0x50390, TPL_SPRITE_END_POSE = 0x5051A, TPL_SPRITE_WAIT = 0x505A0, TPL_TIMER_WAIT = 0x505B4, TPL_SPRITE_GLIDE_A = 0x50694,
    TPL_SPRITE_GLIDE_B = 0x5074E, TPL_SPRITE_DIVE = 0x50804, TPL_SPRITE_RISE = 0x508B8, TPL_SPRITE_DRIFT_A = 0x50972, TPL_SPRITE_DRIFT_B = 0x50A2C,
    TPL_SPRITE_LEAP = 0x50AC2, TPL_SPRITE_WALK = 0x50BDE, TPL_SPRITE_RUN = 0x50C98, TPL_SPRITE_SLOW_A = 0x50D12, TPL_SPRITE_SLOW_B = 0x50D8C,
    TPL_SPRITE_CHIRP = 0x50DFA, TPL_SPRITE_STOP = 0x50E70, TPL_SPRITE_JUMP = 0x50EF6, TPL_SPRITE_FALL = 0x50F8E,
    MOVE_TO_BOULDER = 1, MOVE_TO_LEDGE_END = 2, MOVE_TO_PLAYER = 3, BOULDER_WAIT_X = 0x5AD, OTTER_HELPER_KIND = 3, PLAYER_EVENT_RIDE = 0x100000,
    SOUND_CHIRP = 0x34, SOUND_SPLASH = 0x25, EVENT_BIT_WATER = 0x19, WATER_LINE_OFFSET = 0x14, GRAVITY = 0x5555, FALL_SPEED = 0x70000
};

static void chirp(void) { if (gs.sfx_enabled) audio_effect_play(SOUND_CHIRP); }
static void collide(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                       /* ROM 0x78F0A */

static Object *sprite_spawn(Object *self, uint32_t tpl, OwnerState *o) { return container_spawn_in_list_a(self, tpl, o); }

/* the sprite starts on the last frame of its animation */
static void sprite_last_frame(Object *sprite) {
    if (!sprite) return;
    sprite->data.sprite_actor.timer = 0;
    sprite->data.sprite_actor.frame_request = (uint16_t)(rom16(sprite->data.sprite_actor.anim) - 1);
}

/* ROM 0x503E8: takes the next step of the table: routines run at once, a template is entered */
static void next_step(Object *self, Object **link, OwnerState *o) {
    for (;;) {
        uint32_t e = o->spawn_list_b + (uint32_t)o->spawn_param * STEP_BYTES, step, a, b;
        o->spawn_param++;
        step = rom32(e);
        if (!step) {                                                                    /* end of the table: from the start again */
            if (gs.boulder_splashed) {
                if (o->spawn_list_b == STEPS_FIRST) o->spawn_list_b = STEPS_FIRST_AFTER;
                else if (o->spawn_list_b == STEPS_SECOND) { o->spawn_list_b = STEPS_SECOND_AFTER; chirp(); }
            }
            o->spawn_param = 0;
            continue;
        }
        a = rom32(e + 4); b = rom32(e + 8);
        o->work_0 = (uint16_t)(a >> 16); o->work_1 = (uint16_t)a;
        o->work_2 = (uint16_t)(b >> 16); o->work_3 = (uint16_t)b;
        if (!(step & 0x80000000u)) { container_enter_template(self, step, o); return; }
        script_run(0u - step, self, link, o);
    }
}
/* ROM 0x503E2: the move is over (event (0, 0) is taken back) */
static void step_done(Object *self, Object **link, OwnerState *o) {
    o->events &= ~(uint32_t)EV(0, 0);
    next_step(self, link, o);
}

#define STEP_CTRL(name, byte, bit) \
    static void name(Object *self, Object **link, OwnerState *o) { if (o->events & EV(byte, bit)) step_done(self, link, o); }
STEP_CTRL(ctrl_arrived, 0, 0)          /* ROM 0x504CA, 0x50546, 0x5077A, 0x50830, 0x50AEE, 0x50C0A */
STEP_CTRL(ctrl_animation_end, 1, 2)    /* ROM 0x50606, 0x506C0, 0x508E4, 0x5099E, 0x50CC4, 0x50D3E, 0x50DB8, 0x50E26, 0x50E9C */
STEP_CTRL(ctrl_landed, 2, 7)           /* ROM 0x50A58 */
STEP_CTRL(ctrl_hit_water, 0, 1)        /* ROM 0x50F22 */

/* ROM 0x503D6: the one controller that ends the move when event (0, 0) is clear (template 0x503BE) */
static void step_done_when_clear(Object *self, Object **link, OwnerState *o) { if (!(o->events & EV(0, 0))) step_done(self, link, o); }

static void nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }    /* ROM 0x503BA, 0x503BC, 0x504A8, 0x5059E */

static void start_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x50372 */
    (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    sprite_spawn(self, TPL_START_TIMER, o);
}
static void flip_step(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->base_attr ^= OWNER_HFLIP; }   /* ROM 0x50480 */
static void land_step(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; collision_actor_attach_below(o); }   /* ROM 0x50488 */
static void ride_pose_step(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->state_id = 7; }   /* ROM 0x505C6 */
static void helper_step(Object *self, Object **link, OwnerState *o) {        /* ROM 0x505CE: the otter helps Pocahontas */
    (void)self; (void)link;
    player.touched_object = o;
    player.object->events |= PLAYER_EVENT_RIDE;
    player.helper_kind = OTTER_HELPER_KIND;
    gs.hints[HINT_DEER].done = 0xFF;
    o->state_id = 0;
}

static void end_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x504AA */
    (void)self; (void)link; (void)o; gs.group_kill_request = 0xFF;
}
static void end_pose_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x504D6 */
    (void)link;
    sprite_last_frame(sprite_spawn(self, TPL_SPRITE_END_POSE, o));
}
static void end_pose_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x50508 */
    (void)self; (void)link;
    if (player.object->state_id == 1) o->events |= EV(0, 0);
}
static void wait_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50552 */
    (void)link;
    o->events &= ~(uint32_t)EV(0, 0);
    sprite_last_frame(sprite_spawn(self, TPL_SPRITE_WAIT, o));
    sprite_spawn(self, TPL_TIMER_WAIT, o);
}

static void glide_init(Object *self, OwnerState *o, uint32_t sprite) {
    o->events &= ~(uint32_t)EV(1, 2);
    o->base_attr |= OWNER_HFLIP;
    o->base_attr &= 0xEFFF;
    sprite_spawn(self, sprite, o);
}
static void glide_a_init(Object *self, Object **link, OwnerState *o) { (void)link; glide_init(self, o, TPL_SPRITE_GLIDE_A); }   /* ROM 0x50614 */
static void glide_b_init(Object *self, Object **link, OwnerState *o) { (void)link; glide_init(self, o, TPL_SPRITE_GLIDE_B); }   /* ROM 0x506CE */
/* ROM 0x5063E, 0x506F8, 0x5091C, 0x509D6: both speeds die away, without collision */
static void coast_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, 0, 0x1000, 0);
    owner_approach(o, &o->vel_y, 0, 0x1000, 0);
    o->x += o->vel_x;
    o->y += o->vel_y;
}

static void dive_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50786 */
    (void)link;
    o->base_attr &= 0xEFFF;
    sprite_spawn(self, TPL_SPRITE_DIVE, o);
}
static void surface_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x5083C */
    (void)link;
    o->base_attr |= 0x1000;
    sprite_spawn(self, TPL_SPRITE_RISE, o);
}
/* ROM 0x507A4: swims down towards (work_1, work_3), steering x so that it arrives with y */
static void dive_state(Object *self, Object **link, OwnerState *o) {
    int16_t dx = (int16_t)(o->work_1 - gs.actor_origin_x), dy = (int16_t)(o->work_3 - gs.actor_origin_y);
    (void)self; (void)link;
    o->vel_y += 0x1000;
    if (o->vel_y >= 0x20000) o->vel_y = 0x20000;
    if (dy) {
        int16_t q = (int16_t)((int32_t)(int16_t)(o->vel_y >> 8) * dx / dy);
        o->vel_x = (int16_t)(uint16_t)((uint16_t)q << 8);             /* the ROM shifts before it sign extends */
    }
    if (gs.actor_origin_y >= (int16_t)o->work_3) o->events |= EV(0, 0);
    o->x += o->vel_x;
    o->y += o->vel_y;
}
static void surface_state(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x5085A */
    int16_t dx = (int16_t)(o->work_1 - gs.actor_origin_x), dy = (int16_t)(o->work_3 - gs.actor_origin_y);
    (void)self; (void)link;
    o->vel_y -= 0x1000;
    if (o->vel_y < -0x20000) o->vel_y = -0x20000;
    if (dy) {
        int16_t q = (int16_t)((int32_t)(int16_t)(o->vel_y >> 8) * dx / dy);
        o->vel_x = (int32_t)q * 256;
    }
    if (gs.actor_origin_y <= (int16_t)o->work_3) o->events |= EV(0, 0);
    o->x += o->vel_x;
    o->y += o->vel_y;
}

static void drift_init(Object *self, OwnerState *o, uint32_t sprite) {
    o->events &= ~(uint32_t)EV(1, 2);
    o->base_attr &= 0xE7FF;
    sprite_spawn(self, sprite, o);
}
static void drift_a_init(Object *self, Object **link, OwnerState *o) { (void)link; drift_init(self, o, TPL_SPRITE_DRIFT_A); }   /* ROM 0x508F2 */
static void drift_b_init(Object *self, Object **link, OwnerState *o) { (void)link; drift_init(self, o, TPL_SPRITE_DRIFT_B); }   /* ROM 0x509AC */

static void leap_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50A66 */
    (void)link;
    o->events &= ~(uint32_t)EV(2, 7);
    o->base_attr |= OWNER_HFLIP;
    o->base_attr &= 0xEFFF;
    o->vel_x = -0x20000;
    o->vel_y = (int32_t)0xFFFB8000;
    sprite_spawn(self, TPL_SPRITE_LEAP, o);
}
static void leap_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x50AA0 */
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    collide(o);
}

/* the x of the end of the ground ahead, work_3 pixels short of it */
static uint16_t short_of_ledge_end(const OwnerState *o) {
    int16_t ahead, behind, d;
    player_chain_extents(o, &ahead, &behind);                                           /* ROM 0x5239A */
    d = (int16_t)(ahead - (int16_t)o->work_3);
    if (o->base_attr & OWNER_HFLIP) d = (int16_t)-d;
    return (uint16_t)(d + gs.actor_origin_x);
}

static void walk_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50AFA */
    uint32_t mode = ((uint32_t)o->work_0 << 16) | o->work_1;
    (void)link;
    o->vel_y = 0;
    sprite_spawn(self, TPL_SPRITE_WALK, o);
    if (mode == MOVE_TO_BOULDER) {
        const OwnerState *boulder = gs.boulder_group->data.container.actor;
        o->work_1 = boulder->state_id == 1 ? (uint16_t)((int16_t)(boulder->x >> 16) + 0x28) : (uint16_t)BOULDER_WAIT_X;
    } else if (mode == MOVE_TO_LEDGE_END) {
        o->work_1 = short_of_ledge_end(o);
    } else if (mode == MOVE_TO_PLAYER) {
        int16_t x = (int16_t)((int16_t)(player.object->x >> 16) + player.object->anchor->x), d = (int16_t)o->work_3;
        if (o->base_attr & OWNER_HFLIP) d = (int16_t)-d;
        o->work_1 = (uint16_t)(x - d);
    }
}
static void run_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x50C16 */
    (void)link;
    o->vel_y = 0;
    sprite_spawn(self, TPL_SPRITE_RUN, o);
    if (o->work_1 == MOVE_TO_LEDGE_END && !o->work_0) o->work_1 = short_of_ledge_end(o);
}
static void head_for_target(OwnerState *o, int32_t speed, int32_t accel) {
    int16_t d;
    owner_approach(o, &o->vel_x, speed, accel, 1);
    d = (int16_t)(o->work_1 - gs.actor_origin_x);
    if (o->base_attr & OWNER_HFLIP) d = (int16_t)-d;
    if (d < 0) o->events |= EV(0, 0);
    collide(o);
}
static void walk_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; head_for_target(o, 0x20000, 0x5000); }   /* ROM 0x50BA8 */
static void run_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; head_for_target(o, 0x30000, 0x2800); }    /* ROM 0x50C62 */

static void slow_init(Object *self, OwnerState *o, uint32_t sprite) {
    owner_approach(o, &o->vel_x, 0, 0x2000, 0);
    o->events &= ~(uint32_t)EV(1, 2);
    sprite_spawn(self, sprite, o);
}
static void slow_a_init(Object *self, Object **link, OwnerState *o) { (void)link; slow_init(self, o, TPL_SPRITE_SLOW_A); }   /* ROM 0x50CD2 */
static void slow_b_init(Object *self, Object **link, OwnerState *o) { (void)link; slow_init(self, o, TPL_SPRITE_SLOW_B); }   /* ROM 0x50D4C */

static void chirp_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x50DC6 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    sprite_spawn(self, TPL_SPRITE_CHIRP, o);
    chirp();
}
static void stop_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50E34 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    o->vel_x = 0;
    sprite_spawn(self, TPL_SPRITE_STOP, o);
    chirp();
}

/* ROM 0x50FA2: a splash when it reaches the water line, once */
static void splash_check(OwnerState *o) {
    uint32_t line;
    if (o->events & EV(0, 1)) return;
    line = player_trigger_line_find(o, EVENT_BIT_WATER, WATER_LINE_OFFSET);
    if (!line) return;
    effect_splash_spawn(gs.actor_origin_x, (int16_t)trigger_lines_u16(line + 2));
    if (gs.sfx_enabled) audio_effect_play(SOUND_SPLASH);
}
static void jump_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50EAA */
    (void)link;
    o->events &= 0xFDFB7FFFu;
    o->vel_y = (int32_t)0xFFFC0000;
    sprite_spawn(self, TPL_SPRITE_JUMP, o);
}
static void jump_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x50ED0 */
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    splash_check(o);
    collide(o);
}
static void fall_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x50F2E */
    (void)link;
    sprite_spawn(self, TPL_SPRITE_FALL, o);
}
static void fall_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x50F46 */
    (void)self; (void)link;
    o->vel_y += GRAVITY; if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
    owner_approach(o, &o->vel_x, 0, 0x666, 0);
    splash_check(o);
    collide(o);
}

void objscripts_register_otter(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x50372, start_init }, { 0x503BA, nothing }, { 0x503BC, nothing }, { 0x503D6, step_done_when_clear }, { 0x50480, flip_step }, { 0x50488, land_step },
        { 0x504A8, nothing }, { 0x504AA, end_init }, { 0x504CA, ctrl_arrived }, { 0x504D6, end_pose_init }, { 0x50508, end_pose_state },
        { 0x50546, ctrl_arrived }, { 0x50552, wait_init }, { 0x5059E, nothing }, { 0x505C6, ride_pose_step }, { 0x505CE, helper_step },
        { 0x50606, ctrl_animation_end }, { 0x50614, glide_a_init }, { 0x5063E, coast_state },
        { 0x506C0, ctrl_animation_end }, { 0x506CE, glide_b_init }, { 0x506F8, coast_state },
        { 0x5077A, ctrl_arrived }, { 0x50786, dive_init }, { 0x507A4, dive_state },
        { 0x50830, ctrl_arrived }, { 0x5083C, surface_init }, { 0x5085A, surface_state },
        { 0x508E4, ctrl_animation_end }, { 0x508F2, drift_a_init }, { 0x5091C, coast_state },
        { 0x5099E, ctrl_animation_end }, { 0x509AC, drift_b_init }, { 0x509D6, coast_state },
        { 0x50A58, ctrl_landed }, { 0x50A66, leap_init }, { 0x50AA0, leap_state },
        { 0x50AEE, ctrl_arrived }, { 0x50AFA, walk_init }, { 0x50BA8, walk_state },
        { 0x50C0A, ctrl_arrived }, { 0x50C16, run_init }, { 0x50C62, run_state },
        { 0x50CC4, ctrl_animation_end }, { 0x50CD2, slow_a_init }, { 0x50D3E, ctrl_animation_end }, { 0x50D4C, slow_b_init },
        { 0x50DB8, ctrl_animation_end }, { 0x50DC6, chirp_init }, { 0x50E26, ctrl_animation_end }, { 0x50E34, stop_init },
        { 0x50E9C, ctrl_animation_end }, { 0x50EAA, jump_init }, { 0x50ED0, jump_state },
        { 0x50F22, ctrl_hit_water }, { 0x50F2E, fall_init }, { 0x50F46, fall_state },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
