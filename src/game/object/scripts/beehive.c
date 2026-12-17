/* The beehive (spawn group 0x45B72, ROM 0x45B28..0x464E6). It hangs until Meeko (or a second actor that another level registers) reaches the 32x32
 * spot given at spawn, then drops; where it lands it bursts and three swarms of bees come out. The first swarm chases the actor given at spawn,
 * the second follows the first and the third follows the second. Level 1 does not spawn it (the spawn routines of later levels do). */
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "object/object_data.h"
#include "object/world.h"
#include "collision/ground.h"
#include "object/owner_motion.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_HIVE_GROUP = 0x45B72, TPL_HIVE_HANGING = 0x45C0A, TPL_HIVE_FALLING = 0x45D0A, TPL_HIVE_BURSTING = 0x45DB0,
    TPL_HIVE_TIMER = 0x45BF8, TPL_HIVE_FIGURE = 0x45CE2, TPL_BURST_FIGURE = 0x45CF6, TPL_FALL_CAMERA = 0x45D80, TPL_BURST_CAMERA = 0x45E38,
    TPL_SWARM_A = 0x45EFE, TPL_SWARM_B = 0x45F16, TPL_SWARM_C = 0x45F2E,
    TPL_SWARM_A_FLY = 0x460BA, TPL_SWARM_B_FLY = 0x46146, TPL_SWARM_C_FLY = 0x461D2,
    TPL_SWARM_A_CHASE = 0x4625E, TPL_SWARM_B_CHASE = 0x4636E, TPL_SWARM_C_CHASE = 0x4642A,
    TPL_BEES_A_OUT = 0x46132, TPL_BEES_B_OUT = 0x461BE, TPL_BEES_C_OUT = 0x4624A, TPL_BEES_A = 0x4635A, TPL_BEES_B = 0x46416, TPL_BEES_C = 0x464D2,
    SCRIPT_GROUP_END = 0x77524,
    EV_BURST_DONE = EV(1, 2), EV_WOKEN = EV(1, 3), EV_DISTURBED = EV(1, 5), EV_LANDED = EV(2, 7),
    HIVE_CHARACTER = 0x1D, BEE_CHARACTER = 0x25, SOUND_FALL = 0x36, SOUND_SWARM = 0x24, SOUND_BEES = 0xA4, SPOT = 0x20, SPOT_INSET = 0x10,
    EVENT_FLAG_BEES_END = 0x40000000, FALL_ACCEL = 0x5555, FALL_SPEED = 0x30000, OUT_DX = 0x1E, OUT_DY = 0xA,
    CHASE_DY = 0x28, CHASE_GAIN_SHIFT = 14, CHASE_MAX_X = 0x40000, CHASE_MAX_Y = 0x30000
};

static OwnerState *swarm_a, *swarm_b;    /* -0x6B2E / -0x6B2A: the leaders the second and third swarm follow */
static uint8_t     swarms_alive;         /* -0x6B26 */

/* C only: replaces the pixel part of a 16.16 position */
static void set_pixel(int32_t *v, int16_t px) { *v = (int32_t)(((uint32_t)(uint16_t)px << 16) | ((uint32_t)*v & 0xFFFF)); }
/* C only: the state switch of the controllers (clr.w $5A, then 0x786EE) */
static void change(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }
/* C only: the guarded audio_effect_play calls */
static void sound(uint8_t id) { if (gs.sfx_enabled) audio_effect_play(id); }

/* C only: the world_spawn + place sequence of ROM 0x45B36 / 0x45E4E.. */
static OwnerState *spawn_at(uint32_t tpl, int16_t x, int16_t y, OwnerState *target) {
    Object *g = world_spawn(tpl);
    OwnerState *a;
    if (!g) return 0;
    a = g->data.container.actor;
    set_pixel(&a->x, x); set_pixel(&a->y, y);
    a->chase_target = target;
    return a;
}

/* ROM 0x45B28: the hive at (x, y), woken at (spot_x, spot_y); its bees chase `target` */
void beehive_spawn(int16_t x, int16_t y, int16_t spot_x, int16_t spot_y, OwnerState *target) {
    OwnerState *a;
    gs.level_event_flags &= 0x7FFFFFFFu;
    a = spawn_at(TPL_HIVE_GROUP, x, y, target);
    if (!a) return;
    a->work_2 = (uint16_t)(spot_x - SPOT_INSET);
    a->work_3 = (uint16_t)(spot_y - SPOT_INSET);
}

/* ROM 0x45E46: the three swarms */
static void release_swarms(int16_t x, int16_t y, OwnerState *target) {
    swarm_a = spawn_at(TPL_SWARM_A, x, y, target);
    swarms_alive = 1;
    swarm_b = spawn_at(TPL_SWARM_B, x, y, target);
    swarms_alive++;
    spawn_at(TPL_SWARM_C, x, y, target);
    swarms_alive++;
    sound(SOUND_SWARM);
}

static void waiting_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45BB2 */
    (void)link; if (o->events & EV_WOKEN) change(self, o, TPL_HIVE_HANGING);
}
static void waiting_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45BCE */
    (void)link;
    o->character_id = HIVE_CHARACTER;
    o->events &= ~(uint32_t)EV_WOKEN;
    container_spawn_in_list_a(self, TPL_HIVE_TIMER, o);
    o->cull_flags = OWNER_CULL_WIDE | OWNER_CULL_TALL;
}
static void hanging_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45C22 */
    (void)link; if (o->events & EV_DISTURBED) change(self, o, TPL_HIVE_FALLING);
}
static void hanging_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45C3E */
    (void)link; container_spawn_in_list_a(self, TPL_HIVE_FIGURE, o);
}
/* C only: the box test of ROM 0x45C76 / 0x45CBE */
static int in_spot(const OwnerState *o, int16_t x, int16_t y) {
    int16_t dx = (int16_t)(x - (int16_t)o->work_2), dy;
    if (dx < 0) return 0;
    dy = (int16_t)(y - (int16_t)o->work_3);
    return dy >= 0 && dx < SPOT && dy < SPOT;
}
static void hanging_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x45C56 */
    const OwnerState *m = gs.meeko_actor, *d = gs.hive_disturber;
    (void)self; (void)link;
    /* the ROM adds the anchor's x to both coordinates of Meeko */
    if (in_spot(o, (int16_t)((m->x >> 16) + m->anchor->x), (int16_t)((m->y >> 16) + m->anchor->x))) o->events |= EV_DISTURBED;
    if (d && in_spot(o, (int16_t)((d->x >> 16) + d->anchor->x), (int16_t)(d->y >> 16))) o->events |= EV_DISTURBED;
}
static void falling_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45D22 */
    (void)link; if (o->events & EV_LANDED) change(self, o, TPL_HIVE_BURSTING);
}
static void falling_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x45D3E: the camera follows the hive */
    (void)link;
    container_spawn_in_list_a(self, TPL_HIVE_FIGURE, o);
    container_spawn_in_list_a(self, TPL_FALL_CAMERA, o);
    gs.player_character_id = HIVE_CHARACTER;
    gs.meeko_actor->events &= 0xFFFFF000u;
}
static void falling_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x45D8E */
    (void)self; (void)link;
    o->vel_y += FALL_ACCEL;
    if (o->vel_y - FALL_SPEED >= 0) o->vel_y = FALL_SPEED;
    collision_move_actor(o, -16, -32, 16, 0);                                                        /* ROM 0x78F0A */
}
static void bursting_ctrl(Object *self, Object **link, OwnerState *o) {         /* ROM 0x45DC8: rts */
    (void)self; (void)link; (void)o;
}
static void bursting_init(Object *self, Object **link, OwnerState *o) {         /* ROM 0x45DCA */
    Object *f;
    (void)link;
    sound(SOUND_FALL);
    o->cull_flags = 0;
    f = container_spawn_in_list_a(self, TPL_BURST_FIGURE, o);
    if (f) f->data.sprite_actor.frame_request = 1;
    release_swarms((int16_t)((o->x >> 16) + o->anchor->x), (int16_t)(o->y >> 16), o->chase_target);
    container_spawn_in_list_a(self, TPL_BURST_CAMERA, o);
}

/* ---- the swarms ---- */
/* ROM 0x45F8E, 0x4600A, 0x4606E */
static void swarm_a_start_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_WOKEN) change(self, o, TPL_SWARM_A_FLY); }
static void swarm_b_start_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_WOKEN) change(self, o, TPL_SWARM_B_FLY); }
static void swarm_c_start_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_WOKEN) change(self, o, TPL_SWARM_C_FLY); }
static void swarm_a_start_init(Object *self, Object **link, OwnerState *o) {    /* ROM 0x45FAA */
    (void)link;
    o->character_id = BEE_CHARACTER;
    sound(SOUND_BEES);
    container_spawn_in_list_a(self, 0x45FE0, o);
}
static void swarm_b_start_init(Object *self, Object **link, OwnerState *o) {    /* ROM 0x46026 */
    (void)link; o->character_id = BEE_CHARACTER; container_spawn_in_list_a(self, 0x46044, o);
}
static void swarm_c_start_init(Object *self, Object **link, OwnerState *o) {    /* ROM 0x4608A */
    (void)link; o->character_id = BEE_CHARACTER; container_spawn_in_list_a(self, 0x460A8, o);
}

/* ROM 0x460D2, 0x4615E, 0x461EA */
static void swarm_a_fly_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_BURST_DONE) change(self, o, TPL_SWARM_A_CHASE); }
static void swarm_b_fly_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_BURST_DONE) change(self, o, TPL_SWARM_B_CHASE); }
static void swarm_c_fly_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_BURST_DONE) change(self, o, TPL_SWARM_C_CHASE); }

/* ROM 0x464E6: the offset from the swarm to the actor it chases (the ROM adds the anchor to x only) */
static void to_target(const OwnerState *o, int16_t *dx, int16_t *dy) {
    const OwnerState *t = o->chase_target;
    if (!t) { *dx = *dy = 0; return; }                                                              /* C only: level 1 gives no target */
    *dx = (int16_t)((t->x >> 16) + t->anchor->x - (o->x >> 16));
    *dy = (int16_t)((t->y >> 16) - (o->y >> 16));
}
/* C only: the shared body of ROM 0x460EE, 0x4617A and 0x46206: the bees come out on the side of the target */
static void come_out(Object *self, OwnerState *o, uint32_t figure) {
    int16_t dx, dy;
    container_spawn_in_list_a(self, figure, o);
    o->cull_flags = OWNER_CULL_NEVER;
    to_target(o, &dx, &dy);
    if (dx < 0) { set_pixel(&o->x, (int16_t)((o->x >> 16) - OUT_DX)); o->base_attr ^= OWNER_HFLIP; }
    else set_pixel(&o->x, (int16_t)((o->x >> 16) + OUT_DX));
    set_pixel(&o->y, (int16_t)((o->y >> 16) - OUT_DY));
}
static void swarm_a_fly_init(Object *self, Object **link, OwnerState *o) { (void)link; come_out(self, o, TPL_BEES_A_OUT); }     /* ROM 0x460EE */
static void swarm_b_fly_init(Object *self, Object **link, OwnerState *o) { (void)link; come_out(self, o, TPL_BEES_B_OUT); }     /* ROM 0x4617A */
static void swarm_c_fly_init(Object *self, Object **link, OwnerState *o) { (void)link; come_out(self, o, TPL_BEES_C_OUT); }     /* ROM 0x46206 */

static void chase_ctrl(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }    /* ROM 0x46276, 0x46386, 0x46442: rts */
static void chase_a_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x46278 */
    (void)link; container_spawn_in_list_a(self, TPL_BEES_A, o); o->events &= ~(uint32_t)EV_WOKEN;
}
static void chase_b_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x46388 */
    (void)link; container_spawn_in_list_a(self, TPL_BEES_B, o); o->events &= ~(uint32_t)EV_WOKEN;
}
static void chase_c_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x46444 */
    (void)link; container_spawn_in_list_a(self, TPL_BEES_C, o); o->events &= ~(uint32_t)EV_WOKEN;
}
/* C only: the shared start of the chase states: the level's "bees end" event */
static int bees_ended(void) {
    if (!(gs.level_event_flags & EVENT_FLAG_BEES_END)) return 0;
    if (--swarms_alive == 0) gs.level_event_flags &= ~(uint32_t)EVENT_FLAG_BEES_END;
    return 1;
}
static void chase_a_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x46296: accelerates towards the target */
    int16_t dx, dy;
    if (bees_ended()) { audio_sound_stop(SOUND_BEES); script_run(SCRIPT_GROUP_END, self, link, o); return; }
    to_target(o, &dx, &dy);
    dy = (int16_t)(dy - CHASE_DY);
    o->vel_x += (int32_t)((uint32_t)(int32_t)dx << CHASE_GAIN_SHIFT);
    o->vel_y += (int32_t)((uint32_t)(int32_t)dy << CHASE_GAIN_SHIFT);
    if (o->vel_x < -CHASE_MAX_X) o->vel_x = -CHASE_MAX_X;
    if (o->vel_x > CHASE_MAX_X) o->vel_x = CHASE_MAX_X;
    if (o->vel_y < -CHASE_MAX_Y) o->vel_y = -CHASE_MAX_Y;
    if (o->vel_y > CHASE_MAX_Y) o->vel_y = CHASE_MAX_Y;
    o->x += o->vel_x; o->y += o->vel_y;
}
/* C only: ROM 0x463C8 / 0x46484: halves the distance to the leading swarm */
static void follow(OwnerState *o, const OwnerState *leader) {
    int32_t x, y;
    if (!leader) return;
    x = (int32_t)((uint32_t)leader->x + ((uint32_t)(uint16_t)leader->anchor->x << 16));
    y = (int32_t)((uint32_t)leader->y + ((uint32_t)(uint16_t)leader->anchor->y << 16));
    o->x += (x - o->x) >> 1;
    o->y += (y - o->y) >> 1;
}
static void chase_b_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x463A6 */
    if (bees_ended()) { script_run(SCRIPT_GROUP_END, self, link, o); return; }
    follow(o, swarm_a);
}
static void chase_c_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x46462 */
    if (bees_ended()) { script_run(SCRIPT_GROUP_END, self, link, o); return; }
    follow(o, swarm_b);
}

void objscripts_register_beehive(void) {
    script_register(0x45BB2, waiting_ctrl);       script_register(0x45BCE, waiting_init);
    script_register(0x45C22, hanging_ctrl);       script_register(0x45C3E, hanging_init);      script_register(0x45C56, hanging_state);
    script_register(0x45D22, falling_ctrl);       script_register(0x45D3E, falling_init);      script_register(0x45D8E, falling_state);
    script_register(0x45DC8, bursting_ctrl);      script_register(0x45DCA, bursting_init);
    script_register(0x45F8E, swarm_a_start_ctrl); script_register(0x45FAA, swarm_a_start_init);
    script_register(0x4600A, swarm_b_start_ctrl); script_register(0x46026, swarm_b_start_init);
    script_register(0x4606E, swarm_c_start_ctrl); script_register(0x4608A, swarm_c_start_init);
    script_register(0x460D2, swarm_a_fly_ctrl);   script_register(0x460EE, swarm_a_fly_init);
    script_register(0x4615E, swarm_b_fly_ctrl);   script_register(0x4617A, swarm_b_fly_init);
    script_register(0x461EA, swarm_c_fly_ctrl);   script_register(0x46206, swarm_c_fly_init);
    script_register(0x46276, chase_ctrl);         script_register(0x46278, chase_a_init);      script_register(0x46296, chase_a_state);
    script_register(0x46386, chase_ctrl);         script_register(0x46388, chase_b_init);      script_register(0x463A6, chase_b_state);
    script_register(0x46442, chase_ctrl);         script_register(0x46444, chase_c_init);      script_register(0x46462, chase_c_state);
}
