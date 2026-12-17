/* A stone slab and the spot that drops it (ROM 0x565D6..0x567FE, 0x56850, hit response 0x568A2). Unreached: no code calls the spawn routine. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/world.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_SLAB_GROUP = 0x5661E, TPL_SPOT_GROUP = 0x56828, TPL_SPRITE_SLAB = 0x56684, TPL_SPRITE_SPOT = 0x5688E, TPL_BOX = 0x566F0,
    TPL_SLIDE = 0x56710, TPL_FALL = 0x567A6, SLAB_X = 0x73A, SLAB_Y = 0x54F, SPOT_X = 0x753, SPOT_Y = 0x552,
    FALL_ACCEL = 0x888, FALL_SPEED = 0xB333, NUDGE = -0x2000, LOOSE_FRAME = 3
};

static OwnerState *slab;        /* -0x6B86 */
static Object *slab_sprite;     /* -0x6B82 */

static void move(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                          /* ROM 0x78F0A */

static Object *spawn_at(uint32_t tpl, int16_t x, int16_t y) {
    Object *g = world_spawn(tpl); OwnerState *o;
    if (!g) return 0;
    o = g->data.container.actor;
    o->x = (int32_t)(((uint32_t)o->x & 0xFFFF) | ((uint32_t)(uint16_t)x << 16));
    o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | ((uint32_t)(uint16_t)y << 16));
    return g;
}

/* ROM 0x565D6, 0x565F4, 0x56802 (unreached) */
void stone_slab_spawn(void) {
    Object *g = spawn_at(TPL_SLAB_GROUP, SLAB_X, SLAB_Y);
    gs.stone_slab_moving = 0;
    slab = g ? g->data.container.actor : 0;
    spawn_at(TPL_SPOT_GROUP, SPOT_X, SPOT_Y);
}

/* ROM 0x568A2: something passing to the right of the spot sets the slab going */
static void spot_hit(OwnerState *me, OwnerState *other) { if (other->x >= me->x && slab) slab->events |= EV(1, 5); }

static void idle(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }        /* ROM 0x5665E, 0x567BE */
static void slab_group_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x56660 */
    (void)link;
    slab_sprite = container_spawn_in_list_a(self, TPL_SPRITE_SLAB, o);
    if (slab_sprite) { slab_sprite->data.sprite_actor.frame_request = 0; slab_sprite->data.sprite_actor.timer = 0; }
}
static void rest_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x566B0 */
    (void)link; if (o->events & EV(1, 5)) { o->initial_frame = 0; container_enter_template(self, TPL_SLIDE, o); }
}
static void rest_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x566CC */
    (void)link; o->state_id = 0; o->events &= ~(uint32_t)EV(1, 5); container_spawn_in_list_a(self, TPL_BOX, o);
}
static void rest_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; move(o); }   /* ROM 0x56708 */
static void slide_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x56728 */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_FALL, o); }
}
static void slide_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x56744 */
    (void)self; (void)link;
    o->state_id = 0; gs.stone_slab_moving = 0xFF; o->events &= ~(uint32_t)EV(1, 2);
    if (slab_sprite) slab_sprite->data.sprite_actor.timer = 1;
}
static void slide_state(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x56760 */
    (void)self; (void)link;
    if (slab_sprite && (int16_t)slab_sprite->data.sprite_actor.frame_request >= LOOSE_FRAME) {
        o->vel_x = (o->base_attr & 0x800) ? -NUDGE : NUDGE;
        owner_approach(o, &o->vel_y, FALL_SPEED, FALL_ACCEL, 0);
    }
    o->y += o->vel_y;
}
static void fall_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->state_id = 0; }   /* ROM 0x567C0 */
static void fall_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x567C8 */
    (void)self; (void)link;
    owner_approach(o, &o->vel_y, FALL_SPEED, FALL_ACCEL, 0);
    if (o->events & EV(2, 7)) o->vel_x = 0;
    move(o);
}
static void spot_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x5686A */
    (void)link; o->state_id = 0; o->events &= ~(uint32_t)EV(1, 5); container_spawn_in_list_a(self, TPL_SPRITE_SPOT, o);
}

void objscripts_register_stone_slab(void) {
    hit_response_register(0x568A2, spot_hit);
    script_register(0x5665E, idle); script_register(0x56660, slab_group_init);
    script_register(0x566B0, rest_ctrl); script_register(0x566CC, rest_init); script_register(0x56708, rest_state);
    script_register(0x56728, slide_ctrl); script_register(0x56744, slide_init); script_register(0x56760, slide_state);
    script_register(0x567BE, idle); script_register(0x567C0, fall_init); script_register(0x567C8, fall_state);
    script_register(0x56868, idle); script_register(0x5686A, spot_init);
}
