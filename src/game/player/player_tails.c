/* Hand ported parts ("tails") of the player's state templates that the generator (tools/gen_player_states.py) does not decode: the states in
 * which the player interacts with Meeko (ROM 0x3A01E .. 0x3B7E0), the pose changes (0x3C450, 0x3CAB8), water landing (0x3CC3A) and the
 * template 0x3EF5A. Each function carries its ROM address in the comment above it. */
#include "input/pad.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "camera/camera_follow.h"
#include "core/random.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "meeko/meeko.h"
#include "level/level_hints.h"
#include "collision/surface.h"
#include "level/trigger_lines.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    EV_MEEKO_ON_GROUND = 0x8000, EV_MEEKO_BLOCKED = 0x10000000, STATE_MEEKO_FALL = 0x14, MEEKO_SURFACE = 0x39FFA,
    EV_FLIGHT_STARTED = 0x1000000, VEL_Y_WATER_REST = 0x1C000
};

/* ROM 0x3A0A4 (state of template 0x3A01E, the player carries Meeko): looks at Meeko (gs.meeko_actor) and raises (1, 6) when he is on the carrying surface, (1, 7) when he is not */
static void player_tail_carry_meeko_watch(Object *self, Object **link, OwnerState *o) {
    OwnerState *m = gs.meeko_actor;
    (void)self; (void)link;
    if (m->state_id == STATE_MEEKO_FALL || (m->events & EV_MEEKO_BLOCKED)) o->events |= EV(1, 7);
    else if (m->events & EV_MEEKO_ON_GROUND) {
        if ((m->ground_ref & 0xFFFFFF) == MEEKO_SURFACE) o->events |= EV(1, 6); else o->events |= EV(1, 7);
    }
    player_move_standing(o);
}

/* ROM 0x3A012 (callback of the hands, surface template 0x39FFA): Meeko has grabbed them: raises (1, 6) so that she lifts him */
static void player_tail_hands_grabbed(Surface *surface, OwnerState *actor) {
    (void)surface; (void)actor;
    if (player.object) player.object->events |= EV(1, 6);
}

/* ROM 0x3A13C (init of 0x3A0FA, the player lifts Meeko): a grunt now and then */
static void player_tail_lift_meeko_grunt(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (random_below(2) == 1 && gs.sfx_enabled) audio_effect_play(0xB8);
    player.pose_sprite = container_spawn_in_list_a(self, 0x3A180, o);
}

/* ROM 0x3A194 (state of 0x3A0FA): Meeko is set to the height the frame of the lift gives (word table 0x3A1CC) while he is on the ground */
static void player_tail_lift_meeko_height(Object *self, Object **link, OwnerState *o) {
    OwnerState *m = gs.meeko_actor;
    (void)self; (void)link;
    if (!(m->events & EV_MEEKO_ON_GROUND)) o->events |= EV(1, 6);
    else {
        uint16_t frame = player.pose_sprite->data.sprite_actor.frame_request;
        m->y = (int32_t)(((uint32_t)rom16(0x3A1CC + (uint32_t)frame * 2) << 16) | ((uint32_t)m->y & 0xFFFF));
    }
    player_move_standing(o);
}

/* The "hold" sprite of the throw template 0x3AFBC is kept in -0x6CFE: its frame drives the events of the state (a flag byte shares the long) */
static Object *hold_sprite;
static uint8_t hold_flag;

/* ROM 0x3B060 (init of 0x3AFBC): a2 is the sprite spawned by the generated part */
static void player_tail_throw_keep_sprite(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    hold_sprite = container_last_spawned(); hold_flag = 0;
}

/* ROM 0x3B07E (state of 0x3AFBC) */
static void player_tail_throw_by_frame(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (!hold_flag && hold_sprite->data.sprite_actor.frame_request == 7) { hold_flag = 1; player_move_standing(o); return; }
    if (o->events & 0x10) o->events |= EV(1, 7);
    if (o->events & 0x800000) {
        if (hold_sprite->data.sprite_actor.frame_request == 4) o->events |= EV(1, 5);
        if (hold_sprite->data.sprite_actor.frame_request == 0xD) o->events |= EV(1, 6);
    }
    if (hold_flag) {
        if (hold_sprite->data.sprite_actor.frame_request == 0xF && !(o->events & 0x1000)) o->events |= EV(1, 2);
        if (hold_sprite->data.sprite_actor.frame_request == 6 && !(o->events & 0x2000)) o->events |= EV(1, 3);
    }
    player_move_standing(o);
}

/* ROM 0x3B6D2 (init of 0x3B622): the pose sprite starts at frame 6 and the template is left when its timer fires */
static void player_tail_pose_from_frame_6(Object *self, Object **link, OwnerState *o) {
    Object *s = container_last_spawned();
    (void)link;
    s->data.sprite_actor.timer = 0;
    s->data.sprite_actor.frame_request = 6;
    o->events |= EV(1, 2);
    container_spawn_in_list_a(self, 0x3B70E, o);
}

/* ROM 0x3B7E0 (init of 0x3B794): the actor origin is the saved position */
static void player_tail_origin_from_saved(Object *self, Object **link, OwnerState *o) {
    (void)link;
    gs.actor_origin_x = (int16_t)(player.saved_position >> 16); gs.actor_origin_y = (int16_t)player.saved_position;
    container_spawn_in_list_a(self, 0x3B804, o);
}

/* ROM 0x3C510 (init of 0x3C450): the saved position moves 0x11 pixels in the facing direction and the player turns round */
static void player_tail_turn_round(Object *self, Object **link, OwnerState *o) {
    int16_t d = 0x11;
    (void)link;
    if (o->base_attr & OWNER_HFLIP) d = (int16_t)-d;
    player.saved_position = (player.saved_position & 0xFFFF) | ((uint32_t)(uint16_t)((int16_t)(player.saved_position >> 16) + d) << 16);
    o->base_attr ^= OWNER_HFLIP;
    container_spawn_in_list_a(self, 0x3C556, o);
    container_spawn_in_list_a(self, 0x3C56A, o);
}

/* ROM 0x3CB3E (init of 0x3CAB8): level 1: from x 0x740 on the time limit of the end sequence starts */
static void player_tail_start_end_limit(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    player.switch_lock++;
    if (gs.level_number == 1 && (uint16_t)(o->x >> 16) >= 0x740) { gs.hints[HINT_BUSH].done = 0xFF; meeko.first_climb_passed = 0xFF; gs.hints[HINT_FIRST_CLIMB].frames = 0xE10; }
}

/* ROM 0x3EFBA (state of 0x3EF5A): follows the player */
static void player_tail_follow_player(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->x = player.object->x; o->y = player.object->y;
}

/* ROM 0x3DE0E (init of 0x3DD4C): the hint about this move is no longer needed */
static void player_tail_move_hint_seen(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; gs.hints[HINT_LOWER_PATH].done = 0xFF; }

/* ROM 0x3DE3C (state of 0x3DD4C): at full speed into a wall */
static void player_tail_run_into_wall(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (player_wall_ahead(o, 0x28) && (o->vel_x == 0x40000 || o->vel_x == -0x40000)) o->events |= EV(1, 6);
    player_move_standing(o);
}

/* ROM 0x3E1D2 (state of 0x3E0B2): a falling pose; with the first ability and B held she falls more gently; past 0x32 pixels she raises (1, 5) */
static void player_tail_ledge_fall(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if ((gs.player_flags & 1) && (pad[0].current & PAD_B)) { player.health = 0; owner_approach(o, &o->vel_y, 0x70000, 0x2AAA, 0); }
    else { player.health = 5; owner_approach(o, &o->vel_y, 0x70000, 0x5555, 0); }
    if (o->events & OWNER_INPUT_BACK) owner_approach(o, &o->vel_x, 0, 0x1000, 1);
    player_trigger_probe(o);
    player_ledge_check(o, 0x3E276);
    player_ledge_check_b(o, 0x3E276);
    if ((int32_t)((uint32_t)o->y - player.fall_mark) >= 0x320000) o->events |= EV(1, 5);
    player_move_standing(o);
}

/* two probe steps of `step` pixels at `speed` in the facing direction */
static void stride(OwnerState *o, int32_t speed, int16_t step) {
    o->vel_x = (o->base_attr & OWNER_HFLIP) ? -speed : speed;
    player_probe_move(o, step, 0); player_probe_move(o, step, 0);
}

/* ROM 0x3E2C4 (ctrl of 0x3E292): away from a trigger line of type 4, the walking stride follows the animation */
static void player_tail_stride_fast_ctrl(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (!player.trigger_line || trigger_lines_u16(player.trigger_line + 6) != 4) {
        if ((o->events & 0x41000u) == 0x41000u) {
            stride(o, 0x20000, 13);                                                  /* ROM 0x3E38E */
            if (player_enter_by_pose_frame(self, o, 0x3E3B6, 0x3DD4C)) return;
        }
    }
    if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, 0x3E3BA, o); }
}

/* ROM 0x3E8C4 (ctrl of 0x3E892): the same for the slower stride */
static void player_tail_stride_slow_ctrl(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (!player.trigger_line || trigger_lines_u16(player.trigger_line + 6) != 4) {
        if ((o->events & 0x41000u) == 0x41000u) {
            stride(o, 0x18000, 12);                                                  /* ROM 0x3E98E */
            if (player_enter_by_pose_frame(self, o, 0x3E9B6, 0x3D8C8)) return;
        }
    }
    if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, 0x3E9BA, o); }
}

/* ROM 0x3ECE0 (ctrl of 0x3EC9E) */
static void player_tail_stride_stop_ctrl(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if ((o->events & 0x41000u) == 0x41000u && player_enter_by_pose_frame(self, o, 0x3EDAA, 0x3CFA2)) return;
    if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, 0x3EDAE, o); }
}

void objscripts_register_player_tails(void) {
    script_register(0x3DE0E, player_tail_move_hint_seen);
    script_register(0x3DE3C, player_tail_run_into_wall);
    script_register(0x3E1D2, player_tail_ledge_fall);
    script_register(0x3E2C4, player_tail_stride_fast_ctrl);
    script_register(0x3E8C4, player_tail_stride_slow_ctrl);
    script_register(0x3ECE0, player_tail_stride_stop_ctrl);
    surface_callback_register(0x3A012, player_tail_hands_grabbed);
    script_register(0x3A0A4, player_tail_carry_meeko_watch);
    script_register(0x3A13C, player_tail_lift_meeko_grunt);
    script_register(0x3A194, player_tail_lift_meeko_height);
    script_register(0x3B060, player_tail_throw_keep_sprite);
    script_register(0x3B07E, player_tail_throw_by_frame);
    script_register(0x3B6D2, player_tail_pose_from_frame_6);
    script_register(0x3B7E0, player_tail_origin_from_saved);
    script_register(0x3C510, player_tail_turn_round);
    script_register(0x3CB3E, player_tail_start_end_limit);
    script_register(0x3EFBA, player_tail_follow_player);
}
