/* Hand ported parts of the walking states: walk start (template 0x3CE46) and walk loop (template 0x3CFA2). The generated state data
 * (player_states_data.c) covers the rest of those templates and runs these as the tails after the decoded part. */
#include "player/player.h"
#include "player/player_states.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_WALK_START_INIT_TAIL = 0x3CF30, ROM_WALK_CTRL_TAIL = 0x3D0E6, ROM_WALK_STATE = 0x3D14C, ROM_WALK_STOP_HELPER = 0x3D3D0, TPL_IDLE = 0x39BA2,
    TPL_WALK_CROUCH_STOP = 0x3D6A2, TPL_WALK_START_SPRITE = 0x3CF76, LEDGE_TABLE_WALK = 0x3D19C,
    WALK_SPEED = 0x10000, WALK_SPEED_SLOW = 0x20000 /* ROM 0x3D178 approaches 2.0 off camera lines, 1.0 on them */, WALK_ACCEL = 0x1800,
    GROUND_TAG_GRAB_POINT = 2, PLAYER_FLAG_ACTION = 0x20, FIELD_VEL_X_UNUSED = 0
};

/* ROM 0x3CF30: when the walk starts from a grab point of a moving surface, leave it at walking speed in the facing direction */
static void walk_start_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if ((o->ground_ref >> 24) == GROUND_TAG_GRAB_POINT) {
        o->events &= ~(uint32_t)EV(2, 7);
        o->vel_x = (o->base_attr & OWNER_HFLIP) ? -WALK_SPEED : WALK_SPEED;
        o->vel_y = 0;
    }
    container_spawn_in_list_a(self, TPL_WALK_START_SPRITE, o);
}

/* ROM 0x3D0E6: the tail of the walk controller: the action pad bit together with a held event leaves the walk for the crouch/stop state */
static void walk_ctrl_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if ((gs.player_flags & PLAYER_FLAG_ACTION) && (o->events & EV(3, 6))) {
        o->initial_frame = 0;                       /* the original clears the same word of the object at +0xC(a1) */
        container_enter_template(self, TPL_WALK_CROUCH_STOP, o);
    }
}

/* ROM 0x3D14C: walk speed: slower on a camera trigger line, then the ledge check and the move */
static void walk_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, player_on_camera_line() ? WALK_SPEED : WALK_SPEED_SLOW, WALK_ACCEL, 1);
    player_ledge_check(o, LEDGE_TABLE_WALK);
    player_move_standing(o);
}

/* ROM 0x3D3D0: helper of the stop rules: probe a move 5 pixels forward and drop back to idle */
static void walk_stop_to_idle(Object *self, Object **link, OwnerState *o) {
    (void)link;
    player_probe_move(o, 5, 0);
    container_enter_template(self, TPL_IDLE, o);
}

/* ROM 0x3A5FA: helper of the jump landing: two probe moves of 14 px forward (the second continues from the first's result) */
static void jump_land_probe(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    player_probe_move(o, 14, 0);
    player_probe_move(o, 14, 0);
}

void objscripts_register_player_walk(void) {
    script_register(ROM_WALK_START_INIT_TAIL, walk_start_init_tail);
    script_register(ROM_WALK_CTRL_TAIL, walk_ctrl_tail);
    script_register(ROM_WALK_STATE, walk_state);
    script_register(ROM_WALK_STOP_HELPER, walk_stop_to_idle);
    script_register(0x3A5FA, jump_land_probe);
}
