/* The rustling bush of level 1 (spawn group 0x493A2, ROM 0x493E2..0x49672): it rustles while the deer waits; a jump into it while the deer
 * is waiting startles the deer (bit 0 of gs.level_event_flags). */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "core/random.h"
#include "player/player.h"
#include "collision/ground.h"
#include "audio_ctl.h"
#include "level/level_hints.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_BUSH_IDLE = 0x49400, TPL_BUSH_RUSTLE = 0x494C8, TPL_BUSH_SHAKEN = 0x49588, TPL_BUSH_STILL = 0x49622,
    TPL_SPRITE_IDLE = 0x4949A, TPL_SPRITE_RUSTLE = 0x49574, TPL_SPRITE_SHAKEN = 0x4960E, TPL_SPRITE_STILL = 0x49660, TPL_DROP_GROUP = 0x496A0,
    TPL_DROP_APPEAR = 0x498A2, TPL_DROP_TIMER = 0x49890, TPL_DROP_FALL = 0x498F0, TPL_DROP_BREAK = 0x499D2, TPL_DROP_SLIDE = 0x49A5A, TPL_DROP_PUSHED = 0x49B12,
    TPL_DROP_SPRITE_FALL = 0x499A2, TPL_DROP_SPRITE_BREAK = 0x49A46, TPL_DROP_SPRITE_SLIDE = 0x49AFE, TPL_DROP_SPRITE_PUSHED = 0x49BA0,
    TPL_POT_GROUP = 0x496F0, TPL_POT_TIMER = 0x49C00, TPL_POT_APPEAR = 0x49C12, TPL_POT_REST = 0x49C5C, TPL_POT_BREAK = 0x49CD2,
    TPL_POT_SPRITE_REST = 0x49CBE, TPL_POT_SPRITE_BREAK = 0x49D30, SOUND_POT_BREAK = 0x9C,
    TPL_PLANK_TIMER = 0x4978C, TPL_PLANK_PLACED = 0x4979E, TPL_PLANK_SURFACE = 0x497FC, PLANK_SLOPE_RECORD = 0x49822,
    SCRIPT_GROUP_END = 0x77524,
    CHARACTER_DROP = 0x81, ROM_WATER_GROUND = 0x4F990, SOUND_BREAK = 0x36,
    ROM_CHECK_PLAYER_JUMPS_IN = 0x494AE, STATE_PLAYER_JUMPS_IN = 0x12,
    RUSTLE_X_SPAN = 0x32, RUSTLE_Y_SPAN = 5, RUSTLE_ODDS = 0x78,
    DEER_STARTLED = 1, DEER_WAITING = 2, HINT_FRAMES_2 = 0xE10, HINT_FRAMES_3 = 0x1C20
};

static void change_template(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

static void restart_sprite(void) {
    SpriteActorData *s = &container_last_spawned()->data.sprite_actor;
    s->timer = 0; s->frame_request = 0;
}

static void nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }    /* ROM 0x493FE, 0x4963A, 0x49674 */

static void start_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x493E2 */
    (void)link;
    if (!(o->events & EV(1, 5))) change_template(self, o, TPL_BUSH_IDLE);
}

static void idle_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49418 */
    if (o->events & EV(1, 1)) script_run(ROM_CHECK_PLAYER_JUMPS_IN, self, link, o);
    if (o->events & EV(0, 0)) change_template(self, o, TPL_BUSH_SHAKEN);
    else if (o->events & EV(1, 5)) change_template(self, o, TPL_BUSH_RUSTLE);
}
static void idle_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49458 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 5);
    gs.level_event_flags &= ~(uint32_t)DEER_WAITING;
    container_spawn_in_list_a(self, TPL_SPRITE_IDLE, o);
    restart_sprite();
}
static void idle_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x49486 */
    (void)self; (void)link;
    if (gs.level_event_flags & DEER_WAITING) o->events |= EV(1, 5);
}

static void rustle_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x494E0 */
    if (o->events & EV(1, 1)) script_run(ROM_CHECK_PLAYER_JUMPS_IN, self, link, o);
    if (o->events & EV(0, 0)) change_template(self, o, TPL_BUSH_SHAKEN);
    else if (o->events & EV(1, 2)) change_template(self, o, TPL_BUSH_IDLE);
}
static void rustle_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x4951E */
    (void)link;
    o->events &= ~(uint32_t)(EV(1, 5) | EV(1, 2));
    container_spawn_in_list_a(self, TPL_SPRITE_RUSTLE, o);
}
/* ROM 0x4953C: now and then picks a spot in the bush, then calls 0x49674, which is a bare rts: nothing falls. The draws are kept because
 * they advance the random sequence. */
static void rustle_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    if (random_below(RUSTLE_ODDS) != RUSTLE_ODDS / 2) return;
    random_below(RUSTLE_Y_SPAN);
    random_below(RUSTLE_X_SPAN);
}

static void shaken_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x495A0 */
    (void)link;
    if ((o->events & (EV(0, 0) | EV(1, 2))) == (EV(0, 0) | EV(1, 2))) change_template(self, o, TPL_BUSH_STILL);
}
static void shaken_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x495C0: also re-arms two hints */
    (void)link;
    gs.hints[HINT_SWITCH_CHARACTER].done = 0xFF;
    gs.hints[HINT_DEER].frames = HINT_FRAMES_2;
    gs.hints[HINT_BUSH].frames = HINT_FRAMES_3;
    o->events &= ~(uint32_t)(EV(0, 0) | EV(1, 2));
    container_spawn_in_list_a(self, TPL_SPRITE_SHAKEN, o);
    gs.level_event_flags |= DEER_STARTLED;
}
static void shaken_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x495FA */
    (void)self; (void)link;
    if (player.object->state_id != STATE_PLAYER_JUMPS_IN) o->events |= EV(0, 0);
}
static void still_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4963C */
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_STILL, o);
    restart_sprite();
}

/* ---- what a shaken bush drops (group 0x496A0, ROM 0x49844..0x49B98): it falls, lands, and then slides and can be pushed like a log ---- */
static void enter_drop(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }
static void rewind_sprite(Object *sprite) {      /* a new figure's sprite starts held on its first frame */
    if (sprite) { sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 0; }
}
static void drop_move(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                     /* ROM 0x78F0A */

static void drop_wait_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x4985C */
    (void)link; if (o->events & EV(1, 3)) enter_drop(self, o, TPL_DROP_APPEAR);
}
static void drop_wait_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x49878 */
    (void)link; container_spawn_in_list_a(self, TPL_DROP_TIMER, o);
}
static void drop_appear_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x498BA */
    (void)link; container_enter_template(self, TPL_DROP_SLIDE, o);
}
static void drop_appear_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x498C8 */
    (void)self; (void)link;
    o->state_id = 0; o->character_id = CHARACTER_DROP;
    o->log_moving_right = 1; o->log_moving_left = 1; o->roll_velocity = 0;
    collision_actor_attach_below(o);
}
/* ROM 0x49908, 0x499B6 */
static void drop_fall_ctrl(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if ((o->events & EV(2, 7)) && (o->ground_ref & 0xFFFFFF) == ROM_WATER_GROUND) o->events |= EV(1, 5);
    if ((o->events & (EV(1, 5) | EV(2, 7))) == (EV(1, 5) | EV(2, 7))) enter_drop(self, o, TPL_DROP_SLIDE);
    else if (o->events & EV(2, 7)) enter_drop(self, o, TPL_DROP_BREAK);
}
static void drop_fall_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x4994E */
    (void)link;
    o->state_id = 0; o->cull_flags = OWNER_CULL_NEVER;
    rewind_sprite(container_spawn_in_list_a(self, TPL_DROP_SPRITE_FALL, o));
    o->events &= ~(uint32_t)(EV(1, 5) | EV(3, 2));
}
static void drop_fall_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49980 */
    (void)self; (void)link;
    o->vel_y += 0x3333;
    if (o->vel_y >= 0x60000) o->vel_y = 0x60000;
    drop_move(o);
}
static void drop_break_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x499EC */
    Object *sprite;
    (void)link;
    o->state_id = 0; o->character_id = 0; o->cull_flags = 0; o->vel_x = 0; o->vel_y = 0;
    sprite = container_spawn_in_list_a(self, TPL_DROP_SPRITE_BREAK, o);
    if (sprite) { sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 1; }
    if (gs.sfx_enabled) audio_effect_play(SOUND_BREAK);
}
static void drop_slide_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49A72 */
    (void)link;
    if (!(o->events & EV(2, 7))) enter_drop(self, o, TPL_DROP_FALL);
    else if (o->events & EV(3, 2)) enter_drop(self, o, TPL_DROP_PUSHED);
}
static void drop_slide_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49AA8 */
    (void)link;
    o->state_id = 1; o->events &= ~(uint32_t)EV(3, 2);
    rewind_sprite(container_spawn_in_list_a(self, TPL_DROP_SPRITE_SLIDE, o));
}
static void drop_slide_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x49AD4 */
    (void)self; (void)link;
    if (o->vel_x > 0) { o->vel_x -= 0x4000; if (o->vel_x < 0) o->vel_x = 0; }
    else if (o->vel_x < 0) { o->vel_x += 0x4000; if (o->vel_x > 0) o->vel_x = 0; }
    drop_move(o);
}
static void drop_pushed_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x49B2A */
    (void)link;
    if (!(o->events & EV(2, 7))) enter_drop(self, o, TPL_DROP_FALL);
    else if (!(o->events & EV(3, 2))) enter_drop(self, o, TPL_DROP_SLIDE);
    else if (o->events & EV(1, 0)) floating_log_clear_direction_flag(o);
}
static void drop_pushed_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x49B6C */
    (void)link;
    o->state_id = 5;
    rewind_sprite(container_spawn_in_list_a(self, TPL_DROP_SPRITE_PUSHED, o));
}
static void drop_pushed_state(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x49B92 */
    (void)self; (void)link; drop_move(o); floating_log_set_direction_flags(o);
}

/* ROM 0x49676: drops an object (group 0x496A0) at (x, y). Its only caller is another level's scene (ROM 0x4F6C4, not ported); the
 * level 1 bush never calls it. */
void bush_drop_spawn(int16_t x, int16_t y) {
    Object *group = world_spawn(TPL_DROP_GROUP);
    OwnerState *g;
    if (!group) return;
    g = group->data.container.actor;
    g->x = (int32_t)(((uint32_t)g->x & 0xFFFF) | ((uint32_t)(uint16_t)x << 16));
    g->y = (int32_t)(((uint32_t)g->y & 0xFFFF) | ((uint32_t)(uint16_t)y << 16));
}

/* ---- two other things a bush could drop; the level 1 bush spawns neither ---- */

/* ROM 0x496C8: drops the pot (group 0x496F0) at (x, y) with its actor's collision flags. Never called. */
void bush_pot_spawn(int16_t x, int16_t y, uint16_t attr) {
    Object *group = world_spawn(TPL_POT_GROUP);
    OwnerState *g;
    if (!group) return;
    g = group->data.container.actor;
    g->base_attr = attr;
    g->x = (int32_t)(((uint32_t)g->x & 0xFFFF) | ((uint32_t)(uint16_t)x << 16));
    g->y = (int32_t)(((uint32_t)g->y & 0xFFFF) | ((uint32_t)(uint16_t)y << 16));
}

static void pot_wait_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x49BCC */
    (void)link; if (o->events & EV(1, 3)) enter_drop(self, o, TPL_POT_APPEAR);
}
static void pot_wait_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x49BE8 */
    (void)link; container_spawn_in_list_a(self, TPL_POT_TIMER, o);
}
static void pot_appear_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49C2A */
    (void)link; container_enter_template(self, TPL_POT_REST, o);
}
static void pot_appear_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49C38 */
    (void)self; (void)link;
    o->state_id = 0; o->character_id = CHARACTER_DROP;
    o->log_moving_right = 1; o->log_moving_left = 1;
    collision_actor_attach_below(o);
}
static void pot_rest_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x49C74 */
    (void)link; if (o->events & EV(3, 2)) enter_drop(self, o, TPL_POT_BREAK);
}
static void pot_rest_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x49C90 */
    (void)link;
    o->state_id = 1;
    rewind_sprite(container_spawn_in_list_a(self, TPL_POT_SPRITE_REST, o));
}
static void pot_rest_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x49CB6 */
    (void)self; (void)link; drop_move(o);
}
static void pot_break_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x49CEC */
    (void)link;
    if (gs.sfx_enabled) audio_effect_play(SOUND_POT_BREAK);
    o->state_id = 0; o->character_id = 0;
    o->events &= ~(uint32_t)EV(3, 2);
    container_spawn_in_list_a(self, TPL_POT_SPRITE_BREAK, o);
}

static void plank_wait_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49758 */
    (void)link; if (o->events & EV(1, 3)) enter_drop(self, o, TPL_PLANK_PLACED);
}
static void plank_wait_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x49774 */
    (void)link; container_spawn_in_list_a(self, TPL_PLANK_TIMER, o);
}
static void plank_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x497B6 */
    if (o->events & EV(1, 5)) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void plank_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x497C6 */
    (void)link; container_spawn_in_list_a(self, TPL_PLANK_SURFACE, o);
}
/* ROM 0x497DE: ends the plank once the watched actor stands on it. Nothing stores that actor, so the ROM would follow a stale pointer. */
static void plank_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (o->watched_actor && o->watched_actor->ground_ref == PLANK_SLOPE_RECORD) o->events |= EV(1, 5);
}

void objscripts_register_bush(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x493E2, start_ctrl }, { 0x493FE, nothing }, { 0x49418, idle_ctrl }, { 0x49458, idle_init }, { 0x49486, idle_state },
        { 0x494E0, rustle_ctrl }, { 0x4951E, rustle_init }, { 0x4953C, rustle_state },
        { 0x495A0, shaken_ctrl }, { 0x495C0, shaken_init }, { 0x495FA, shaken_state },
        { 0x4963A, nothing }, { 0x4963C, still_init }, { 0x49674, nothing },
        { 0x4985C, drop_wait_ctrl }, { 0x49878, drop_wait_init }, { 0x498BA, drop_appear_ctrl }, { 0x498C8, drop_appear_init },
        { 0x49908, drop_fall_ctrl }, { 0x4994E, drop_fall_init }, { 0x49980, drop_fall_state }, { 0x499EA, nothing }, { 0x499EC, drop_break_init },
        { 0x49A72, drop_slide_ctrl }, { 0x49AA8, drop_slide_init }, { 0x49AD4, drop_slide_state },
        { 0x49B2A, drop_pushed_ctrl }, { 0x49B6C, drop_pushed_init }, { 0x49B92, drop_pushed_state },
        { 0x49BCC, pot_wait_ctrl }, { 0x49BE8, pot_wait_init }, { 0x49C2A, pot_appear_ctrl }, { 0x49C38, pot_appear_init },
        { 0x49C74, pot_rest_ctrl }, { 0x49C90, pot_rest_init }, { 0x49CB6, pot_rest_state },
        { 0x49CEA, nothing }, { 0x49CEC, pot_break_init }, { 0x49D2E, nothing },
        { 0x49758, plank_wait_ctrl }, { 0x49774, plank_wait_init }, { 0x497B6, plank_ctrl }, { 0x497C6, plank_init }, { 0x497DE, plank_state },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
