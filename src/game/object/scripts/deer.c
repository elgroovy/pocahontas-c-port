/* The deer of level 1 (spawn group 0x48C2E, ROM 0x48CE6..0x49394). Its behaviour is a table of steps at ROM 0x48C56 run by
 * sequence_next (rule_helpers.c, ROM 0x48D90): the deer waits, is startled, runs ahead, waits for Pocahontas and jumps on. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "core/random.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_SEQUENCE_STEP = 0x48D90, ROM_DEER_STEPS = 0x48C56,
    TPL_DEER_WATCH = 0x48D6A, TPL_DEER_WAIT_A = 0x48DC8, TPL_DEER_WAIT_B = 0x48E2A, TPL_DEER_RUN = 0x49092,
    TPL_SPRITE_STAND = 0x48D56, TPL_SPRITE_IDLE = 0x48F10, TPL_TIMER_FIDGET = 0x48EB6, TPL_SPRITE_RISE = 0x48FA8, TPL_SPRITE_LOOK = 0x4900A,
    TPL_SPRITE_WALK = 0x4907E, TPL_SPRITE_RUN = 0x4917E, TPL_SPRITE_TURN = 0x491F4, TPL_SPRITE_STOP = 0x492AC, TPL_SPRITE_WAIT = 0x4931E,
    DEER_LAYER = 0x7B, DEER_LAYER_BEHIND = 0x7D, DEER_HELPER_KIND = 5, RUN_SPEED = 0x40000, STOP_FRICTION = 0x3000, LEAP_FRAME = 0xB,
    STATE_PLAYER_JUMP = 8, STATE_DEER_MOUNTED = 7, FIDGET_MIN = 0x1E, FIDGET_SPAN = 0x5A, SOUND_FIDGET = 0x3D, SOUND_HOOF = 0x38,
    PLAYER_EVENT_RIDE = 0x100000, STEP_TAG_PLAYER_NEAR = 0x504F4341 /* "POCA" */, STEP_TAG_OFF_SCREEN = 0x4F465321 /* "OFS!" */
};

static void sequence_step(Object *self, Object **link, OwnerState *o) { script_run(ROM_SEQUENCE_STEP, self, link, o); }

static void change_template(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

static void restart_sprite(void) {
    SpriteActorData *s = &container_last_spawned()->data.sprite_actor;
    s->timer = 0; s->frame_request = 0;
}

static void collide(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                       /* ROM 0x78F0A */

static void nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }    /* ROM 0x48D54, 0x48D8E, 0x48E28 */

static void start_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x48D18 */
    (void)link;
    o->character_id = 0; o->state_id = 0; o->layer = DEER_LAYER;
    container_spawn_in_list_a(self, TPL_SPRITE_STAND, o);
    collision_actor_attach_below(o);
    o->spawn_list_b = ROM_DEER_STEPS;
}
static void start_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x48CFE */
    (void)link;
    if (!(o->events & EV(0, 1))) change_template(self, o, TPL_DEER_WATCH);
}
static void step_at_once_ctrl(Object *self, Object **link, OwnerState *o) {      /* ROM 0x48D82: watching, goes to the first step unless the bit is set */
    if (!(o->events & EV(0, 1))) sequence_step(self, link, o);
}
static void step_on_condition_ctrl(Object *self, Object **link, OwnerState *o) { /* ROM 0x490AA, 0x492D8: next step once the state raised the bit */
    if (o->events & EV(0, 1)) sequence_step(self, link, o);
}

static void wait_a_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x48DE0 */
    if (o->events & EV(0, 0)) { sequence_step(self, link, o); return; }
    if (o->events & EV(1, 2)) change_template(self, o, TPL_DEER_WAIT_B);
}
static void wait_a_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x48E04 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_SPRITE_IDLE, o);
    gs.level_event_flags |= 2;
}
static void wait_b_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x48E42 */
    if (o->events & EV(0, 0)) { sequence_step(self, link, o); return; }
    if (o->events & EV(1, 3)) change_template(self, o, TPL_DEER_WAIT_A);
}
static void wait_b_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x48E68 */
    Object *timer;
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_IDLE, o);
    restart_sprite();
    o->events &= ~(uint32_t)EV(1, 3);
    timer = container_spawn_in_list_a(self, TPL_TIMER_FIDGET, o);
    if (timer) timer->data.timer_trigger.timer = (int16_t)(random_below(FIDGET_SPAN) + FIDGET_MIN);
}
static void wait_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x48EC8 */
    (void)self; (void)link;
    if (gs.level_event_flags & 1) o->events |= EV(0, 0);
    if (gs.player_flags & (1u << 5)) gs.group_kill_request = 0xFF;
    if (random_below(0x2D) == 1 && gs.sfx_enabled) audio_effect_play(SOUND_FIDGET);
}

/* ROM 0x48F9A: moves the deer 0x14 pixels back before it rears up */
static void shift_back(OwnerState *o) {
    o->x = (int32_t)((uint32_t)o->x - (0x14u << 16));
    gs.actor_origin_x = (int16_t)(o->x >> 16);
}
static void rise_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x48F3C */
    if (!(o->events & EV(1, 2))) return;
    shift_back(o);
    sequence_step(self, link, o);
}
static void rise_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x48F56 */
    (void)link;
    o->events &= ~(uint32_t)(EV(0, 2) | EV(1, 2));
    o->kept_sprite = container_spawn_in_list_a(self, TPL_SPRITE_RISE, o);
    o->cull_flags = OWNER_CULL_NEVER;
}
static void rise_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x48F80 */
    (void)self; (void)link;
    if (o->kept_sprite->data.sprite_actor.frame_request == LEAP_FRAME) o->layer = DEER_LAYER_BEHIND;
}

static void step_on_animation_ctrl(Object *self, Object **link, OwnerState *o) {      /* ROM 0x48FD4, 0x491AA */
    if (o->events & EV(1, 2)) sequence_step(self, link, o);
}
static void look_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x48FE6 */
    (void)link;
    o->state_id = 0;
    o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_SPRITE_LOOK, o);
}
static void walk_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49036 */
    (void)link;
    if (o->events & EV(1, 2)) change_template(self, o, TPL_DEER_RUN);
}
static void walk_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49052 */
    (void)link;
    o->state_id = 0;
    o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_SPRITE_WALK, o);
}
static void collide_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; collide(o); }   /* ROM 0x49076 */

static void run_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x490B6 */
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_RUN, o);
}
/* ROM 0x490CE: runs until the condition of the current step is met: Pocahontas near ("POCA", within work_3 pixels), the deer off the
 * screen ("OFS!"), or the deer past the x position in work_1 */
static void run_state(Object *self, Object **link, OwnerState *o) {
    uint32_t tag = ((uint32_t)o->work_0 << 16) | o->work_1;
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, RUN_SPEED, RUN_SPEED, 1);
    collide(o);
    if (o->frame_flags == 5 && gs.sfx_enabled) audio_effect_play(SOUND_HOOF);
    if (tag == STEP_TAG_PLAYER_NEAR) {
        int16_t d = (int16_t)((int16_t)(player.object->x >> 16) + player.object->anchor->x - gs.actor_origin_x);
        if (d < 0) d = (int16_t)-d;
        if (d <= (int16_t)o->work_3) o->events |= EV(0, 1);
    } else if (tag == STEP_TAG_OFF_SCREEN) {
        int16_t d = (int16_t)(gs.actor_origin_x - gs.camera_x);
        if (d < -0x64 || d >= 0x1A4) o->events |= EV(0, 1);
    } else if ((int16_t)((int16_t)o->work_1 - gs.actor_origin_x) < 0) o->events |= EV(0, 1);
}

static void turn_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x491B8 */
    (void)link;
    o->base_attr ^= OWNER_HFLIP;
    o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_SPRITE_TURN, o);
}
static void slow_to_stop_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x491DC */
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, 0, STOP_FRICTION, 1);
    collide(o);
}

static void flip_step(Object *self, Object **link, OwnerState *o) {           /* ROM 0x49208: step that turns the deer when its parameter is set */
    (void)self; (void)link;
    if (o->work_1) o->base_attr ^= OWNER_HFLIP;
}
static void set_speed_step(Object *self, Object **link, OwnerState *o) {      /* ROM 0x4921A: step that sets the speeds (-1 = keep) */
    uint32_t vx = ((uint32_t)o->work_0 << 16) | o->work_1, vy = ((uint32_t)o->work_2 << 16) | o->work_3;
    (void)self; (void)link;
    if (vx != 0xFFFFFFFFu) o->vel_x = (int32_t)vx;
    if (vy != 0xFFFFFFFFu) o->vel_y = (int32_t)vy;
}

static void stop_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x4925C */
    if ((o->events & (EV(0, 1) | EV(1, 2))) == (EV(0, 1) | EV(1, 2))) sequence_step(self, link, o);
}
static void stop_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x4926E */
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_STOP, o);
}
static void stop_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x49286 */
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, 0, STOP_FRICTION, 1);
    collide(o);
    if (o->vel_x == 0) o->events |= EV(0, 1);
}

static void jump_wait_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x492E4 */
    (void)link;
    o->state_id = STATE_DEER_MOUNTED;
    container_spawn_in_list_a(self, TPL_SPRITE_WAIT, o);
    restart_sprite();
}
static void jump_wait_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4930A */
    (void)self; (void)link;
    if (player.object->state_id == STATE_PLAYER_JUMP) o->events |= EV(0, 1);
}

static void ride_start_step(Object *self, Object **link, OwnerState *o) {     /* ROM 0x49332: Pocahontas is on the deer: input locked */
    (void)self; (void)link;
    gs.player_area_checks_enabled = 0;
    player.object->input_locked = 1;
    player.touched_object = o;
    player.helper_kind = DEER_HELPER_KIND;
    player.object->events |= PLAYER_EVENT_RIDE;
}
static void ride_end_step(Object *self, Object **link, OwnerState *o) {       /* ROM 0x4935A */
    (void)self; (void)link; (void)o;
    player.object->input_locked = 0;
    gs.player_area_checks_enabled = 1;
}
static void leave_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x49386 */
    (void)self; (void)link; (void)o; gs.group_kill_request = 0xFF;
}
static void stay_active(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x4938E */
    (void)self; (void)link; o->cull_flags = OWNER_CULL_NEVER;
}

void objscripts_register_deer(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x48CFE, start_ctrl }, { 0x48D18, start_init }, { 0x48D54, nothing }, { 0x48D82, step_at_once_ctrl }, { 0x48D8E, nothing },
        { 0x48DE0, wait_a_ctrl }, { 0x48E04, wait_a_init }, { 0x48E28, nothing }, { 0x48E42, wait_b_ctrl }, { 0x48E68, wait_b_init },
        { 0x48EC8, wait_state }, { 0x48F3C, rise_ctrl }, { 0x48F56, rise_init }, { 0x48F80, rise_state },
        { 0x48FD4, step_on_animation_ctrl }, { 0x48FE6, look_init }, { 0x49036, walk_ctrl }, { 0x49052, walk_init }, { 0x49076, collide_state },
        { 0x490AA, step_on_condition_ctrl }, { 0x490B6, run_init }, { 0x490CE, run_state },
        { 0x491AA, step_on_animation_ctrl }, { 0x491B8, turn_init }, { 0x491DC, slow_to_stop_state },
        { 0x49208, flip_step }, { 0x4921A, set_speed_step },
        { 0x4925C, stop_ctrl }, { 0x4926E, stop_init }, { 0x49286, stop_state },
        { 0x492D8, step_on_condition_ctrl }, { 0x492E4, jump_wait_init }, { 0x4930A, jump_wait_state },
        { 0x49332, ride_start_step }, { 0x4935A, ride_end_step }, { 0x49386, leave_ctrl }, { 0x4938E, stay_active },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
