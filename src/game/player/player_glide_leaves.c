/* The leaves that carry Pocahontas in a glide (ROM 0x440D0 spawn, group 0x44140, containers 0x441C8..0x44494): they come in from the screen's
 * left edge after a delay and then swing round her, turning each time they overshoot, until she is on the ground or falls below them. */
#include "player/player.h"
#include "object/world.h"
#include "object/script.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "collision/ground.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_GROUP = 0x44140, TPL_ENTER = 0x441C8, TPL_SWING = 0x4426E, TPL_FALL_AWAY = 0x4436E, TPL_TURN = 0x44414,
    TPL_SPRITE_ENTER = 0x4425A, TPL_SPRITE_SWING = 0x4435A, TPL_SPRITE_FALL = 0x44400, TPL_SPRITE_TURN_A = 0x444F4, TPL_SPRITE_TURN_B = 0x44508,
    SCRIPT_GROUP_END = 0x77524, CHARACTER_LEAF_PAIR = 0x17, BELOW = 0xC8, FIRST_DELAY = 2, PAIR_GAP = 0x1E, SET_GAP = 0x3C,
    SWING_SPEED = 0x40000, SWING_ACCEL = 0x1111, BRAKE = 0x6666, TURN_PUSH_FRAME = 8
};

/* C only: one leaf actor with its limit (+0x62) and delay (+0x64) */
static void spawn_one(int16_t limit, uint16_t delay) {
    Object *g = world_spawn(TPL_GROUP);
    if (!g) return;
    g->data.container.actor->work_0 = (uint16_t)limit;
    g->data.container.actor->work_1 = delay;
}

/* ROM 0x440D0: `sets` pairs of leaves */
void glide_leaves_spawn(unsigned sets) {
    int16_t limit; uint16_t delay = FIRST_DELAY; unsigned i;
    if (!player.object) return;
    limit = (int16_t)((int16_t)(player.object->y >> 16) + BELOW);
    for (i = 0; i < sets; i++, delay = (uint16_t)(delay + SET_GAP)) { spawn_one(limit, delay); spawn_one(limit, (uint16_t)(delay + PAIR_GAP)); }
}

static void move(OwnerState *o) { o->x += o->vel_x; o->y += o->vel_y; }
static void enter(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

/* ROM 0x44578: events (0, 0) and (0, 1) once the leaf is past her in the direction it flies */
static void check_passed(OwnerState *o) {
    const OwnerState *p = player.object;
    int16_t d = (int16_t)((int16_t)(p->x >> 16) + p->anchor->x - (int16_t)(o->x >> 16));
    o->events &= ~(uint32_t)EV(0, 0);
    if (o->base_attr & 0x800) { if (d < 0x14) return; }
    else if (d >= -5) return;
    o->events |= EV(0, 0) | EV(0, 1);
}
/* ROM 0x4451C: follows her height; after the first pass it moves 7/8 as fast as she does */
static void follow_height(OwnerState *o) {
    const OwnerState *p = player.object;
    if (o->events & EV(0, 1)) { o->vel_y = (int32_t)(int16_t)(p->vel_y >> 8) * 7 * 32; return; }
    o->vel_y = ((int32_t)(int16_t)((int16_t)(p->y >> 16) - (int16_t)(o->y >> 16)) * 65536) >> 2;
    if (o->vel_y >= 0x80000) o->vel_y = 0x80000;
    if (o->vel_y < (int32_t)0xFFF80000) o->vel_y = (int32_t)0xFFF80000;
}

static void group_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x44180 */
    (void)link; if (o->events & EV(1, 3)) enter(self, o, TPL_ENTER);
}
static void group_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4419C */
    (void)self; (void)link;
    o->character_id = CHARACTER_LEAF_PAIR; o->cull_flags = 0x20; o->layer = 0x64; o->events &= ~(uint32_t)EV(1, 3);
}
static void group_state(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x441B6: the delay */
    (void)self; (void)link; if (--o->work_1 == 0) o->events |= EV(1, 3);
}
static void enter_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x441E0 */
    (void)link; if (o->events & EV(1, 5)) enter(self, o, TPL_SWING);
}
static void enter_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x441FC */
    (void)link;
    o->events |= EV(1, 5);
    o->x = (int32_t)(((uint32_t)o->x & 0xFFFF) | ((uint32_t)(uint16_t)gs.camera_x << 16));
    o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | ((uint32_t)(uint16_t)((player.object->y >> 16) - 0x64) << 16));
    o->vel_x = (int32_t)(((uint32_t)o->vel_x & 0xFFFF) | (8u << 16));
    container_spawn_in_list_a(self, TPL_SPRITE_ENTER, o);
}
static void enter_state(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x44240 */
    (void)self; (void)link; check_passed(o); follow_height(o); move(o);
}
static void swing_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x44286, 0x442C6 */
    (void)link;
    if (o->events & EV(0, 0)) enter(self, o, TPL_TURN);
    else if (o->events & EV(1, 5)) enter(self, o, TPL_FALL_AWAY);
    else if (o->events & EV(1, 2)) o->events &= ~(uint32_t)EV(1, 2);
}
static void swing_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x442CE */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 5);
    o->layer = (o->base_attr & 0x800) ? 0x76 : 0x8A;
    container_spawn_in_list_a(self, TPL_SPRITE_SWING, o);
}
static void swing_state(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x44300 */
    (void)self; (void)link;
    check_passed(o); follow_height(o);
    owner_approach(o, &o->vel_x, SWING_SPEED, SWING_ACCEL, 1);
    move(o);
    if ((player.object->events & 0x8000) || (int16_t)o->work_0 < (int16_t)(player.object->y >> 16)) o->events |= EV(1, 5);
}
static void fall_ctrl(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }   /* ROM 0x44386 */
static void fall_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x44388 */
    (void)link; o->vel_y = (int32_t)0xFFFFC000; container_spawn_in_list_a(self, TPL_SPRITE_FALL, o);
}
static void fall_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x443AC: until off screen */
    int16_t x, y;
    owner_approach(o, &o->vel_x, SWING_SPEED, SWING_ACCEL, 1);
    move(o);
    x = (int16_t)((int16_t)(o->x >> 16) - gs.camera_x); y = (int16_t)((int16_t)(o->y >> 16) - gs.camera_y);
    if (x < 0 || x >= 0x140 || y < 0 || y >= 0xE0) script_run(SCRIPT_GROUP_END, self, link, o);
}

static void turn_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x4442C */
    (void)link; if (o->events & EV(1, 2)) enter(self, o, TPL_SWING);
}
static void turn_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x44448 */
    (void)link;
    o->base_attr ^= 0x800;
    o->events &= ~(uint32_t)EV(1, 2);
    o->scratch_obj = container_spawn_in_list_a(self, (o->base_attr & 0x800) ? TPL_SPRITE_TURN_B : TPL_SPRITE_TURN_A, o);
}
static void turn_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x44494 */
    Object *sprite = o->scratch_obj;
    (void)self; (void)link;
    if (sprite && (int16_t)sprite->data.sprite_actor.frame_request >= TURN_PUSH_FRAME) owner_approach(o, &o->vel_x, SWING_SPEED, SWING_ACCEL, 1);
    else if (o->vel_x > 0) { o->vel_x -= BRAKE; if (o->vel_x < 0) o->vel_x = 0; }
    else if (o->vel_x < 0) { o->vel_x += BRAKE; if (o->vel_x > 0) o->vel_x = 0; }
    follow_height(o);
    move(o);
}

void objscripts_register_glide_leaves(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x44180, group_ctrl }, { 0x4419C, group_init }, { 0x441B6, group_state }, { 0x441E0, enter_ctrl }, { 0x441FC, enter_init },
        { 0x44240, enter_state }, { 0x44286, swing_ctrl }, { 0x442CE, swing_init }, { 0x44300, swing_state }, { 0x44386, fall_ctrl },
        { 0x44388, fall_init }, { 0x443AC, fall_state }, { 0x4442C, turn_ctrl }, { 0x44448, turn_init }, { 0x44494, turn_state }
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
