/* The running states: run (template 0x3D6A2: controller 0x3D6BA.., init 0x3D7FE.., state 0x3D872..) and the run's second stage (template 0x3D8C8:
 * 0x3D942 / 0x3D9EE / 0x3DA62). The state generator decodes their first parts; these are the tails it leaves. */
#include "player/player.h"
#include "player/player_states.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    ROM_RUN_CTRL_TAIL = 0x3D6BA, ROM_RUN_INIT_TAIL = 0x3D7FE, ROM_RUN_STATE_TAIL = 0x3D872,
    ROM_RUN2_CTRL_TAIL = 0x3D942, ROM_RUN2_INIT_TAIL = 0x3D9EE, ROM_RUN2_STATE_TAIL = 0x3DA62,
    TPL_RUN2 = 0x3D8C8, TPL_RUN2_FRAME_TABLE = 0x3D8C6, TPL_CROUCH_WALK = 0x3CAB8, TPL_3FB1E = 0x3FB1E, TPL_LEDGE_CLIMB = 0x3A9C0, TPL_3E558 = 0x3E558,
    TPL_3DCC2 = 0x3DCC2, TPL_3E46E = 0x3E46E, TPL_3DAB6 = 0x3DAB6, TPL_3DD4C = 0x3DD4C, TPL_3E666 = 0x3E666, TPL_AIR = 0x3EFCC,
    TPL_RUN_SPRITE = 0x3D84A, TPL_RUN2_SPRITE = 0x3DA3A, GROUND_TAG_GRAB_POINT = 2, RUN_SPEED = 0x10000, RUN_TOP_SPEED = 0x30000,
    HEALTH_RUNNING = 5, WALL_NEAR = 0x1E, WALL_AHEAD = 0x28, EV_STATE_HIT = 0x801000u, EV_STATE_WANTED = 0x800000u
};

#define GO(tpl) do { o->initial_frame = 0; container_enter_template(self, (tpl), o); return; } while (0)

/* the run controller's rules after the hit checks */
static void run_rules_after_hit(Object *self, OwnerState *o) {
    if ((o->events & EV_STATE_HIT) == EV_STATE_WANTED) { container_enter_template(self, TPL_3DCC2, o); return; }
    if (o->events & EV(2, 5)) GO(TPL_3E46E);
    if (!(o->events & EV(2, 4))) GO(TPL_3DAB6);
    if (o->events & EV(3, 6)) GO(TPL_3DD4C);
    if (o->events & EV(3, 4)) GO(TPL_3E666);
    if (!(o->events & EV(2, 7))) GO(TPL_AIR);
}

/* ROM 0x3D6BA */
static void run_ctrl_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (o->events & EV(1, 2)) {                                        /* animation ended: the frame the sprite stopped on decides whether the second stage follows */
        uint8_t b = rom8(TPL_RUN2_FRAME_TABLE + o->actor->data.sprite_actor.frame_request);
        o->initial_frame = (uint16_t)((o->initial_frame & 0xFF00) | b);
        if (b != 0xFF) { container_enter_template(self, TPL_RUN2, o); return; }
    }
    if (o->events & EV(0, 5)) GO(TPL_CROUCH_WALK);
    if (o->events & EV(0, 3)) GO(TPL_3FB1E);
    if (o->events & EV(0, 4)) GO(TPL_LEDGE_CLIMB);
    if (o->events & EV(1, 6)) GO(TPL_3E558);
    run_rules_after_hit(self, o);
}

/* ROM 0x3D942 */
static void run2_ctrl_tail(Object *self, Object **link, OwnerState *o) { (void)link; run_rules_after_hit(self, o); }

/* ROM 0x3D7FE / 0x3D9EE: leaving a grab point of a moving surface keeps moving in the facing direction */
static void run_init_common(Object *self, OwnerState *o, uint32_t sprite) {
    if ((o->ground_ref >> 24) == GROUND_TAG_GRAB_POINT) {
        o->events &= ~(uint32_t)EV(2, 7);
        o->vel_x = (o->base_attr & OWNER_HFLIP) ? -RUN_SPEED : RUN_SPEED;
        o->vel_y = 0;
    }
    container_spawn_in_list_a(self, sprite, o);
    player.health = HEALTH_RUNNING;
}
/* ROM 0x3D7FE: run init, first run template */
static void run_init_tail(Object *self, Object **link, OwnerState *o) { (void)link; run_init_common(self, o, TPL_RUN_SPRITE); }
/* ROM 0x3D9EE: run init, second run template */
static void run2_init_tail(Object *self, Object **link, OwnerState *o) { (void)link; run_init_common(self, o, TPL_RUN2_SPRITE); }

/* ROM 0x3D872 / 0x3DA62: ledge look-ahead: event 1.7 while there is ground for at least 30 px and no wall; event 1.6 when a wall is 40 px away at full speed */
static void run_state_tail(Object *self, Object **link, OwnerState *o) {
    int16_t ahead, behind; int32_t speed;
    (void)self; (void)link;
    o->events &= ~(uint32_t)EV(1, 7);
    player_chain_extents(o, &ahead, &behind);
    if (ahead <= WALL_NEAR && !player_wall_ahead(o, WALL_NEAR)) o->events |= EV(1, 7);
    if (player_wall_ahead(o, WALL_AHEAD)) {
        speed = o->vel_x < 0 ? -o->vel_x : o->vel_x;
        if (speed == RUN_TOP_SPEED) o->events |= EV(1, 6);
    }
    player_move_standing(o);
}

void objscripts_register_player_run(void) {
    script_register(ROM_RUN_CTRL_TAIL, run_ctrl_tail);
    script_register(ROM_RUN_INIT_TAIL, run_init_tail);
    script_register(ROM_RUN_STATE_TAIL, run_state_tail);
    script_register(ROM_RUN2_CTRL_TAIL, run2_ctrl_tail);
    script_register(ROM_RUN2_INIT_TAIL, run2_init_tail);
    script_register(ROM_RUN2_STATE_TAIL, run_state_tail);
}
