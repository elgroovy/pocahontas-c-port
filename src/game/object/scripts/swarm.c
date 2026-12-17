/* Level 1 swarm (spawn group 0x47176, child 0x471E6; templates 0x47262, 0x4734C, 0x47466, 0x47590 and the follower 0x47762): a flying creature that moves
 * towards a target point (owner words +0x62/+0x64) with a sine bob (table 0x43F84) and a buzzing sound at random intervals. The templates differ in
 * what the target is (a fixed point, the right edge of the view, Pocahontas, Meeko). The IDA name of the sprites is "twig debris". Names: swarm_*. */
#include "player/player.h"
#include "audio_ctl.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "meeko/meeko.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    EV_FAR = EV(0, 0), EV_PLAYER_IN_BOX = EV(0, 1), EV_MEEKO_IN_BOX = EV(0, 2), EV_MEEKO_IN_PLAYER_BOX = EV(0, 3), EV_CHASING = EV(0, 4),
    LAYER_RIGHT = 0x8A, LAYER_LEFT = 0x76, STEER_ACCEL = 0x1111, STEER_FAR = 0x1E,
    ROM_BOB_TABLE = 0x43F84, BUZZ_SOUND_FIRST = 0xF, BUZZ_SOUNDS = 6, PHASE_STEP = 8,
    VEL_Y_LIMIT = 0x40000, FRAME_TASK_PRIORITY = 0x7000, WALL_TASK_DELAY = 0x3C, WALL_X0 = 0xA70, WALL_X1 = 0xA90, WALL_Y = 0x35C,
    MEEKO_EVENT_STUNG = 0x20000000
};

/* ROM 0x4766C */
static void swarm_set_layer(OwnerState *o) { o->layer = (o->base_attr & OWNER_HFLIP) ? LAYER_LEFT : LAYER_RIGHT; }

/* ROM 0x47682: counts the buzz timer down and plays a buzz at a random time between d0 and d1 frames */
static void swarm_buzz(OwnerState *o, int16_t min_frames, int16_t max_frames) {
    if (--o->work_3) return;
    o->work_3 = (uint16_t)(min_frames + random_below((uint16_t)(max_frames - min_frames)));
    {   uint8_t sound = (uint8_t)(BUZZ_SOUND_FIRST + random_below(BUZZ_SOUNDS));       /* drawn even when the sound is off */
        if (gs.sfx_enabled) audio_effect_play(sound);
    }
}

/* ROM 0x476C6: speeds up towards the target in x (the event "far" is raised when the target is `far_distance` or more ahead), then 0x476FC */
static void swarm_vertical(OwnerState *o) {                          /* ROM 0x476FC */
    int32_t v = (int32_t)((uint32_t)(uint16_t)((int16_t)o->work_1 - gs.actor_origin_y) << 16) >> 3;
    if (v >= VEL_Y_LIMIT) v = VEL_Y_LIMIT;
    if (v < -VEL_Y_LIMIT) v = -VEL_Y_LIMIT;
    o->vel_y = v;
    o->work_2 = (uint16_t)(o->work_2 + PHASE_STEP);
    o->y = (int32_t)((uint32_t)o->y + (uint32_t)(int32_t)(((int8_t)rom8(ROM_BOB_TABLE + (o->work_2 & 0xFF)) >> 6) * 65536));
    o->x += o->vel_x;
    o->y += o->vel_y;
}
/* ROM 0x476C6: accelerates toward the target in work_0/64 */
static void swarm_steer(OwnerState *o, int32_t accel, int32_t target, int16_t far_distance) {
    int16_t d = (int16_t)(o->work_0 - gs.actor_origin_x);
    o->events &= ~(uint32_t)EV_FAR;
    if (!(o->base_attr & OWNER_HFLIP)) d = (int16_t)-d;
    if (d >= far_distance) o->events |= EV_FAR;
    owner_approach(o, &o->vel_x, target, accel, 1);
    swarm_vertical(o);
}

/* the actor's position plus the anchor, as the zone tests of the swarm take it */
/* position with the anchor added */
static void world_pos(const OwnerState *a, int16_t *x, int16_t *y) { *x = (int16_t)((int16_t)(a->x >> 16) + a->anchor->x); *y = (int16_t)((int16_t)(a->y >> 16) + a->anchor->y); }

/* ROM 0x473EC: raises (0, 1) when Pocahontas is inside the box (0xA9D, 0x3BE, 0x80 x 0x4E) and (0, 2) when Meeko is inside the box (0xA33, 0x280, 0x6A x 0xD7).
 * (The original adds the anchor's x to Meeko's y for the second test; kept.) */
static void swarm_boxes(OwnerState *o) {
    int16_t x, y, dx, dy; const OwnerState *m = gs.meeko_actor;
    o->events &= 0xF9FFFFFFu;
    world_pos(player.object, &x, &y);
    dx = (int16_t)(x - 0xA9D); dy = (int16_t)(y - 0x3BE);
    if (!(dx < 0 || dy < 0 || dx >= 0x80 || dy >= 0x4E)) o->events |= EV_PLAYER_IN_BOX;
    x = (int16_t)((int16_t)(m->x >> 16) + m->anchor->x); y = (int16_t)((int16_t)(m->y >> 16) + m->anchor->x);
    dx = (int16_t)(x - 0xA33); dy = (int16_t)(y - 0x280);
    if (!(dx < 0 || dy < 0 || dx >= 0x6A || dy >= 0xD7)) o->events |= EV_MEEKO_IN_BOX;
}

/* ROM 0x4721A (init of 0x471E6) */
static void swarm_init_common(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->character_id = 0x17; o->layer = 0x64; o->cull_flags = 0x60;
    o->events &= ~(uint32_t)EV(1, 3);
    container_spawn_in_list_a(self, 0x47250, o);
    o->work_3 = 0xA;
}

/* ROM 0x472DC / 0x47310 (0x47262: hovers at (0xA91, 0x339)) */
static void swarm_init_hover(Object *self, Object **link, OwnerState *o) {
    (void)link;
    swarm_set_layer(o); o->events &= ~(uint32_t)EV_FAR;
    container_spawn_in_list_a(self, 0x47338, o);
    o->work_0 = 0xA91; o->work_1 = 0x339;
    o->events |= EV_CHASING;
}
/* ROM 0x47310: swarm of template 0x47262: steers to its target, updates its boxes and buzzes */
static void swarm_state_hover(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    swarm_steer(o, STEER_ACCEL, 0x10000, STEER_FAR); swarm_boxes(o); swarm_buzz(o, 0x3C, 0x12C);
}

/* ROM 0x47366 / 0x4738A (0x4734C: leaves along the right edge of the view; ends when it is behind the view) */
static void swarm_init_leave(Object *self, Object **link, OwnerState *o) {
    (void)link;
    swarm_set_layer(o); o->events &= ~(uint32_t)EV_FAR; o->events |= EV_CHASING;
    container_spawn_in_list_a(self, 0x473D8, o);
}
/* ROM 0x4738A: swarm leaving: heads for the top right of the screen and ends its group once there */
static void swarm_state_leave(Object *self, Object **link, OwnerState *o) {
    int16_t x = (int16_t)(gs.camera_x + 0x140), y = gs.camera_y;
    (void)self; (void)link;
    o->work_0 = (uint16_t)x; o->work_1 = (uint16_t)y;
    if ((int16_t)(x - gs.actor_origin_x) < 0 || (int16_t)(y - gs.actor_origin_y) >= 0) { gs.group_kill_request = 0xFF; return; }
    swarm_steer(o, STEER_ACCEL, 0x10000, STEER_FAR); swarm_buzz(o, 0x3C, 0x12C);
}

/* ROM 0x474C4 / 0x474F8 (0x47466: chases Pocahontas) */
static void swarm_init_chase_player(Object *self, Object **link, OwnerState *o) {
    uint8_t *flag = (uint8_t *)o->keep_meeko_task;
    (void)link;
    o->events |= EV_CHASING;
    swarm_set_layer(o); o->events &= ~(uint32_t)EV_FAR;
    container_spawn_in_list_a(self, 0x4757C, o);
    if (flag) *flag = 0xFF;
    if (gs.meeko_was_stung) gs.sting_hint_shown = 0xFF;
}
/* ROM 0x474F8: swarm chasing Pocahontas; flags when Meeko is inside the box around (0xA9D, 0x3BE) */
static void swarm_state_chase_player(Object *self, Object **link, OwnerState *o) {
    int16_t x, y, dx, dy; const OwnerState *m = gs.meeko_actor;
    (void)self; (void)link;
    world_pos(player.object, &x, &y);
    o->work_0 = (uint16_t)x; o->work_1 = (uint16_t)(y - 0x28);
    swarm_steer(o, STEER_ACCEL, 0x20000, STEER_FAR); swarm_buzz(o, 0x3C, 0x12C);
    world_pos(m, &x, &y);
    dx = (int16_t)(x - 0xA9D); dy = (int16_t)(y - 0x3BE);
    if (!(dx < 0 || dy < 0 || dx >= 0x80 || dy >= 0x4E)) o->events |= EV_MEEKO_IN_PLAYER_BOX;
    swarm_boxes(o);
}

/* ROM 0x475DA / 0x475FE (0x47590: chases Meeko; stings him once past x 0xA73) */
static void swarm_init_chase_meeko(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->events &= ~(uint32_t)EV_CHASING;
    swarm_set_layer(o); o->events &= ~(uint32_t)EV_FAR;
    container_spawn_in_list_a(self, 0x47658, o);
}
/* ROM 0x475FE: swarm chasing Meeko; stings him once he runs right past x 0xA73 */
static void swarm_state_chase_meeko(Object *self, Object **link, OwnerState *o) {
    OwnerState *m = gs.meeko_actor; int16_t x = (int16_t)(m->x >> 16), y = (int16_t)(m->y >> 16);
    (void)self; (void)link;
    if (o->vel_x > 0 && x >= 0xA73) { m->events |= MEEKO_EVENT_STUNG; gs.meeko_was_stung = 0xFF; }
    o->work_0 = (uint16_t)(x + 0x1E); o->work_1 = (uint16_t)(y - 0xA);
    swarm_steer(o, 0x10000, 0x40000, 5); swarm_boxes(o); swarm_buzz(o, 0x1E, 0x3C);
}

/* ROM 0x477D2 / 0x47812 (0x47762: the wings; its sprite frame decides whether it accelerates or slows down) */
static void swarm_init_wings(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->driver_sprite = container_spawn_in_list_a(self, (o->base_attr & OWNER_HFLIP) ? 0x47876 : 0x47862, o);
}
/* ROM 0x47812: swarm driven by a sprite: advances from its frame 8 on, brakes before that */
static void swarm_state_wings(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if ((int16_t)o->driver_sprite->data.sprite_actor.frame_request >= 8) owner_approach(o, &o->vel_x, 0x20000, STEER_ACCEL, 1);
    else if (o->vel_x != 0) {
        int32_t v = o->vel_x;
        if (v > 0) { v -= 0x3333; if (v < 0) v = 0; }
        else { v += 0x3333; if (v >= 0) v = 0; }
        o->vel_x = v;
    }
    swarm_vertical(o);
}


/* ROM 0x4719E: keeps Meeko from walking through x 0xA70..0xA90 above y 0x35C until the swarm has started to chase Pocahontas (the flag byte) */
typedef struct WallTask { FrameTask t; uint8_t disabled; } WallTask;
static void swarm_wall_task_run(FrameTask *t) {                      /* ROM 0x471AC */
    OwnerState *m = gs.meeko_actor; int16_t x, y;
    if (((WallTask *)t)->disabled) return;
    world_pos(m, &x, &y);
    if (y >= WALL_Y || x <= WALL_X0 || x >= WALL_X1) return;
    m->x = (int32_t)(((uint32_t)WALL_X0 << 16) | ((uint32_t)m->x & 0xFFFF));
}
static void swarm_wall_task_wait(FrameTask *t) { if (t->timer) return; t->fn = swarm_wall_task_run; }   /* ROM 0x4719E */

/* ROM 0x47148: the swarm group and its wall task */
void swarm_spawn(void) {
    Object *g = world_spawn(0x47176);
    WallTask *t = (WallTask *)frame_task_register(sizeof *t, FRAME_TASK_PRIORITY, swarm_wall_task_wait);
    t->t.timer = WALL_TASK_DELAY; t->disabled = 0;
    if (g) g->data.container.actor->keep_meeko_task = &t->disabled;
}

void objscripts_register_swarm(void) {
    script_register(0x4721A, swarm_init_common);
    script_register(0x472DC, swarm_init_hover); script_register(0x47310, swarm_state_hover);
    script_register(0x47366, swarm_init_leave); script_register(0x4738A, swarm_state_leave);
    script_register(0x474C4, swarm_init_chase_player); script_register(0x474F8, swarm_state_chase_player);
    script_register(0x475DA, swarm_init_chase_meeko); script_register(0x475FE, swarm_state_chase_meeko);
    script_register(0x477D2, swarm_init_wings); script_register(0x47812, swarm_state_wings);
}
