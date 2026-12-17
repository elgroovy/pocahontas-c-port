/* Two scripted Meeko sequences.
 * Walk-in (group 0x5A42E): a watcher waits for Meeko to stand idle, then puts him through his own templates 0x5A4C0..0x5A634: he walks right up to
 * x 0x190 and control returns to his playing state.
 * Carry (group 0x5ACF8): a flying actor comes in from the side Meeko faces, picks him up and flies him to the target region Meeko is in
 * (meeko.target), then leaves upwards. While carrying, Meeko's velocity is copied from the carrier. */
#include "meeko/meeko.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/owner_motion.h"
#include "object/types/spawn_group.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_WALK_STAND = 0x5A4C0, TPL_WALK_START = 0x5A52C, TPL_WALK = 0x5A59E, TPL_WALK_END = 0x5A634, TPL_PLAYING = 0x56B84,
    TPL_WALK_STAND_FIGURE = 0x5A518, TPL_WALK_START_FIGURE = 0x5A584, TPL_WALK_FIGURE = 0x5A5F6, TPL_WALK_END_FIGURE = 0x5A6AE,
    TPL_CARRIER_ARRIVE = 0x5AEE2, TPL_CARRIER_GRAB = 0x5AF7E, TPL_CARRIER_FLY = 0x5B056, TPL_CARRIER_LEAVE = 0x5B16C,
    TPL_CARRIER_APPROACH_FIGURE = 0x5AECE, TPL_CARRIER_ARRIVE_FIGURE = 0x5AF6A, TPL_CARRIER_GRAB_FIGURE = 0x5B042,
    TPL_CARRIER_FLY_FIGURE = 0x5B158, TPL_CARRIER_LEAVE_FIGURE = 0x5B1F2, TPL_CARRIER_LEAVE_TIMER = 0x5B206,
    SCRIPT_GROUP_END = 0x77524,
    EV_STEP_DONE = EV(1, 2), EV_CARRY_STEP = EV(1, 3), EV_WALK_DONE = EV(1, 5), EV_SCRIPTED = EV(0, 7), EV_SWITCH_TEMPLATE = EV(0, 7),
    STATE_STAND = 0, STATE_IDLE = 1, STATE_WALK = 3,
    WALK_END_X = 0x190, WALK_SPEED = 0x28000, WALK_ACCEL = 0x8000,
    SOUND_CARRIER = 0x18,
    CARRIER_START_DX = 0xC8, CARRIER_START_DY = 0x20, CARRIER_SPEED = 0xE0000, CARRIER_GRAB_DY = 0x17, CARRIER_HOLD_DY = 0x23,
    CARRIER_RISE_LIMIT = -0x40000, CARRIER_ACCEL = 0x4000, CARRIER_MAX_SPEED = 0x30000, CARRIER_SINK = 0x1800, CARRIER_LEAVE_SPEED = -0x80000,
    CARRY_CAMERA_X = 0x3C, CARRIER_EVENT_CLEARED = 0x10000000,
    REGION_LEFT_X = 8, REGION_LEFT_Y = 10, REGION_RIGHT_X = 12, REGION_RIGHT_Y = 14
};

/* C only: replaces the pixel part of a 16.16 position */
static void set_pixel(int32_t *v, int16_t px) { *v = (int32_t)(((uint32_t)(uint16_t)px << 16) | ((uint32_t)*v & 0xFFFF)); }
/* C only: the state switch of the controllers (clr.w $5A, then 0x786EE) */
static void change(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

/* ---- walk-in ---- */
static void walk_in_wait_ctrl(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5A46E */
    if (o->events & EV_WALK_DONE) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void walk_in_wait_init(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5A47E */
    (void)self; (void)link;
    o->state_id = STATE_STAND;
    o->events &= ~(uint32_t)EV_WALK_DONE;
    o->cull_flags = OWNER_CULL_NEVER;
}
static void walk_in_wait_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A492: takes Meeko over once he stands idle */
    (void)self; (void)link;
    if (gs.meeko_actor->state_id != STATE_IDLE) return;
    meeko.next_state_tpl = TPL_WALK_STAND;
    gs.meeko_actor->events |= EV_SWITCH_TEMPLATE;
    o->events |= EV_WALK_DONE;
    player.switch_lock = 1;
}
static void walk_in_stand_ctrl(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A4D8 */
    (void)link; if (o->events & EV_STEP_DONE) change(self, o, TPL_WALK_START);
}
static void walk_in_stand_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A4F4 */
    (void)link;
    o->state_id = STATE_STAND;
    o->events &= ~(uint32_t)EV_STEP_DONE;
    container_spawn_in_list_a(self, TPL_WALK_STAND_FIGURE, o);
}
static void walk_in_start_ctrl(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A544 */
    (void)link; if (o->events & EV_STEP_DONE) change(self, o, TPL_WALK);
}
static void walk_in_start_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A560 */
    (void)link;
    o->state_id = STATE_STAND;
    o->events &= ~(uint32_t)EV_STEP_DONE;
    container_spawn_in_list_a(self, TPL_WALK_START_FIGURE, o);
}
static void walk_in_start_state(Object *self, Object **link, OwnerState *o) {    /* ROM 0x5A598 */
    (void)self; (void)link; meeko_move_hull(o);
}
static void walk_in_walk_ctrl(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5A5B6 */
    (void)link; if (o->events & EV_WALK_DONE) change(self, o, TPL_WALK_END);
}
static void walk_in_walk_init(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5A5D2 */
    (void)link;
    o->state_id = STATE_WALK;
    o->events &= ~(uint32_t)EV_WALK_DONE;
    container_spawn_in_list_a(self, TPL_WALK_FIGURE, o);
}
static void walk_in_walk_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5A60A */
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, WALK_SPEED, WALK_ACCEL, 1);
    if ((int16_t)(o->x >> 16) >= WALK_END_X) o->events |= EV_WALK_DONE;
    meeko_move_hull(o);
}
static void walk_in_end_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x5A64C */
    (void)link; if (o->events & EV_STEP_DONE) change(self, o, TPL_PLAYING);
}
static void walk_in_end_init(Object *self, Object **link, OwnerState *o) {       /* ROM 0x5A668 */
    (void)link;
    o->state_id = STATE_WALK;
    o->events &= ~(uint32_t)EV_STEP_DONE;
    o->vel_x = 0;                                                                /* the ROM negates 0 here when flipped */
    o->vel_y = 0;
    player.switch_lock = 0;
    o->events &= ~(uint32_t)EV_SCRIPTED;
    container_spawn_in_list_a(self, TPL_WALK_END_FIGURE, o);
}
static void walk_in_end_state(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5A6C2 */
    (void)self; (void)link; meeko_move_hull(o);
}

/* ---- carry ---- */
static void carrier_approach_ctrl(Object *self, Object **link, OwnerState *o) {  /* ROM 0x5ADD0 */
    (void)link; if (o->events & EV_CARRY_STEP) change(self, o, TPL_CARRIER_ARRIVE);
}
static void carrier_approach_init(Object *self, Object **link, OwnerState *o) {  /* ROM 0x5ADEC */
    const OwnerState *m = gs.meeko_actor;
    int16_t x = (int16_t)(m->x >> 16), y = (int16_t)(m->y >> 16);
    int32_t speed = CARRIER_SPEED;
    (void)link;
    if (gs.sfx_enabled) audio_effect_play(SOUND_CARRIER);
    o->cull_flags = OWNER_CULL_NEVER;
    o->events &= ~(uint32_t)EV_CARRY_STEP;
    if (m->base_attr & OWNER_HFLIP) { x = (int16_t)(x - CARRIER_START_DX); o->base_attr |= OWNER_HFLIP; }
    else { x = (int16_t)(x + CARRIER_START_DX); speed = -speed; o->base_attr &= (uint16_t)~OWNER_HFLIP; }
    set_pixel(&o->x, x); set_pixel(&o->y, (int16_t)(y + CARRIER_START_DY));
    o->vel_x = speed; o->vel_y = 0;
    container_spawn_in_list_a(self, TPL_CARRIER_APPROACH_FIGURE, o);
}
static void carrier_approach_state(Object *self, Object **link, OwnerState *o) { /* ROM 0x5AE80: flies level with Meeko until past him */
    const OwnerState *m = gs.meeko_actor;
    int16_t mx = (int16_t)(m->x >> 16), y = (int16_t)((m->y >> 16) - CARRIER_GRAB_DY), x = gs.actor_origin_x;
    int before;
    (void)self; (void)link;
    gs.actor_origin_y = y;
    set_pixel(&o->y, y);
    before = (o->base_attr & OWNER_HFLIP) ? x < mx : x > mx;
    if (before) meeko_step(o); else o->events |= EV_CARRY_STEP;
}
static void carrier_arrive_ctrl(Object *self, Object **link, OwnerState *o) {    /* ROM 0x5AEFA */
    (void)link; if (o->events & EV_CARRY_STEP) change(self, o, TPL_CARRIER_GRAB);
}
static void carrier_arrive_init(Object *self, Object **link, OwnerState *o) {    /* ROM 0x5AF16 */
    int16_t mx = (int16_t)(gs.meeko_actor->x >> 16);
    (void)link;
    o->events &= ~(uint32_t)EV_CARRY_STEP;
    set_pixel(&o->x, mx);
    gs.actor_origin_x = mx;
    container_spawn_in_list_a(self, TPL_CARRIER_ARRIVE_FIGURE, o);
}
static void carrier_arrive_state(Object *self, Object **link, OwnerState *o) {   /* ROM 0x5AF4C */
    (void)self; (void)link;
    if (!(gs.actor_origin_y > (int16_t)(gs.meeko_actor->y >> 16))) o->events |= EV_CARRY_STEP;
}
static void carrier_grab_ctrl(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5AF96 */
    (void)link; if (o->events & EV_CARRY_STEP) change(self, o, TPL_CARRIER_FLY);
}
static void carrier_grab_init(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5AFB2: takes over Meeko's fall speed */
    const OwnerState *m = gs.meeko_actor;
    int16_t y;
    (void)link;
    o->events &= ~(uint32_t)EV_CARRY_STEP;
    container_spawn_in_list_a(self, TPL_CARRIER_GRAB_FIGURE, o);
    meeko.target_found = 0;
    o->vel_y = m->vel_y;
    meeko.carry_brake = m->vel_y >> 3;
    o->vel_x = 0;
    y = (int16_t)((m->y >> 16) - CARRIER_HOLD_DY);
    set_pixel(&o->y, y);
    gs.actor_origin_y = y;
}
static void carrier_grab_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5B008: brakes the fall and lifts */
    OwnerState *m = gs.meeko_actor;
    (void)self; (void)link;
    meeko_step(o);
    o->vel_y -= meeko.carry_brake;
    if (!(o->vel_y > CARRIER_RISE_LIMIT)) o->events |= EV_CARRY_STEP;
    m->vel_x = o->vel_x; m->vel_y = o->vel_y;
}
static void carrier_fly_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x5B06E */
    (void)link; if (o->events & EV_CARRY_STEP) change(self, o, TPL_CARRIER_LEAVE);
}
static void carrier_fly_init(Object *self, Object **link, OwnerState *o) {       /* ROM 0x5B08A */
    (void)link;
    o->events &= ~(uint32_t)EV_CARRY_STEP;
    container_spawn_in_list_a(self, TPL_CARRIER_FLY_FIGURE, o);
}
static void carrier_fly_state(Object *self, Object **link, OwnerState *o) {      /* ROM 0x5B0A8 */
    OwnerState *m = gs.meeko_actor;
    uint32_t r = meeko.target;
    int16_t x, y;
    (void)self; (void)link;
    meeko_step(o);
    x = gs.actor_origin_x; y = gs.actor_origin_y;
    if (!(o->base_attr & OWNER_HFLIP)) {                                         /* flying left */
        gs.camera_target_x = -CARRY_CAMERA_X;
        if (!(x > (int16_t)rom16(r + REGION_LEFT_X))) o->events |= EV_CARRY_STEP;
        if (y > (int16_t)rom16(r + REGION_LEFT_Y)) goto copy;
        if (!(o->vel_x < -CARRIER_MAX_SPEED)) o->vel_x -= CARRIER_ACCEL;
    } else {
        gs.camera_target_x = CARRY_CAMERA_X;
        if (!(x < (int16_t)rom16(r + REGION_RIGHT_X))) o->events |= EV_CARRY_STEP;
        if (y > (int16_t)rom16(r + REGION_RIGHT_Y)) goto copy;
        if (!(o->vel_x > CARRIER_MAX_SPEED)) o->vel_x += CARRIER_ACCEL;
    }
    o->vel_y += CARRIER_SINK;
    if (o->vel_y >= 0) o->vel_y = 0;
copy:                                                                            /* below the region's height the speed is left alone */
    m->vel_x = o->vel_x; m->vel_y = o->vel_y;
}
static void carrier_leave_ctrl(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5B184 */
    if (o->events & EV_CARRY_STEP) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void carrier_leave_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5B194 */
    (void)link;
    gs.camera_target_x = 0;
    o->events &= ~(uint32_t)EV_CARRY_STEP;
    o->vel_y = CARRIER_LEAVE_SPEED;
    container_spawn_in_list_a(self, TPL_CARRIER_LEAVE_FIGURE, o);
    container_spawn_in_list_a(self, TPL_CARRIER_LEAVE_TIMER, o);
    meeko.target_found = 0xFF;
    gs.level_event_flags &= ~(uint32_t)CARRIER_EVENT_CLEARED;
    meeko.in_play = 1;
}
static void carrier_leave_state(Object *self, Object **link, OwnerState *o) {    /* ROM 0x5B1EA */
    (void)self; (void)link; meeko_step(o);
}

void objscripts_register_meeko_carry(void) {
    script_register(0x5A46E, walk_in_wait_ctrl);     script_register(0x5A47E, walk_in_wait_init);     script_register(0x5A492, walk_in_wait_state);
    script_register(0x5A4D8, walk_in_stand_ctrl);    script_register(0x5A4F4, walk_in_stand_init);
    script_register(0x5A544, walk_in_start_ctrl);    script_register(0x5A560, walk_in_start_init);    script_register(0x5A598, walk_in_start_state);
    script_register(0x5A5B6, walk_in_walk_ctrl);     script_register(0x5A5D2, walk_in_walk_init);     script_register(0x5A60A, walk_in_walk_state);
    script_register(0x5A64C, walk_in_end_ctrl);      script_register(0x5A668, walk_in_end_init);      script_register(0x5A6C2, walk_in_end_state);
    script_register(0x5ADD0, carrier_approach_ctrl); script_register(0x5ADEC, carrier_approach_init); script_register(0x5AE80, carrier_approach_state);
    script_register(0x5AEFA, carrier_arrive_ctrl);   script_register(0x5AF16, carrier_arrive_init);   script_register(0x5AF4C, carrier_arrive_state);
    script_register(0x5AF96, carrier_grab_ctrl);     script_register(0x5AFB2, carrier_grab_init);     script_register(0x5B008, carrier_grab_state);
    script_register(0x5B06E, carrier_fly_ctrl);      script_register(0x5B08A, carrier_fly_init);      script_register(0x5B0A8, carrier_fly_state);
    script_register(0x5B184, carrier_leave_ctrl);    script_register(0x5B194, carrier_leave_init);    script_register(0x5B1EA, carrier_leave_state);
}
