/* The player's falling and landing states: template 0x3F7B6 (controller 0x3F7CE, init 0x3F842, state script 0x3F896) and template 0x3FA1C
 * (controller 0x3FA34, init 0x3FAAC, state script 0x3FAFE), plus the second ledge check (ROM 0x42EF6). */
#include <stdio.h>
#include "player/player.h"
#include "audio_ctl.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_FALL_CTRL = 0x3F7CE, ROM_FALL_INIT = 0x3F842, ROM_FALL_STATE = 0x3F896,
    ROM_LAND_CTRL = 0x3FA34, ROM_LAND_INIT = 0x3FAAC, ROM_LAND_STATE = 0x3FAFE,
    TPL_FALL_SPRITE = 0x3F882, TPL_LAND_SPRITE = 0x3FAEA, TPL_LEDGE_GRAB = 0x3ADCC, TPL_LEDGE_HOP = 0x3B52A, TPL_HARD_LANDING = 0x3F5C0,
    TPL_LANDING = 0x3FA1C, TPL_GLIDE_WHIRL = 0x3EE98, SOUND_GLIDE = 0x48, TPL_AIR = 0x3EFCC, TPL_IDLE = 0x39BA2, LEDGE_TABLE_FALL = 0x3F9F4, LEDGE_TABLE_AIR_NEXT = 0x3F33C, LEDGE_TABLE_JUMP_FALL = 0x3F5A8, EV_LOG_PUSHED = 4, AIR_NEXT_ACCEL = 0x5555, TPL_AIR_NEXT_SPRITE = 0x3F1B6,
    EV_ON_GROUND = 0x8000, EV_GROUND_BELOW = EV(1, 5), EV_ANIM_END = EV(1, 2), EV_GLIDING = EV(1, 6), EV_LEDGE_B = EV(0, 2), EV_LEDGE_FOUND = EV(0, 1),
    FALL_BRAKE_X = 0x1000, FALL_ACCEL = 0xFFFF, FALL_SPEED = 0x70000, GLIDE_ACCEL = 0x5555, GLIDE_SPEED = 0x16666,
    FALL_DAMAGE_HEIGHT = 0x8C0000, GLIDE_RESTART_HEIGHT = 0xC80000, HEALTH_HIDDEN = 0xFF, HEALTH_GLIDING = 7,
    PLAYER_FLAG_ACTION = 0x80, PLAYER_FLAG_LEDGES_B = 0x10, SOUND_LEDGE = 0x42,
    LEDGE_B_REACH_X = 0x2C, LEDGE_B_REACH_Y = 0x10, LEDGE_B_HAND_X = 0xE, LEDGE_B_STAND_X = 0x18, EVENT_BIT_1_6 = 0x400000
};

/* The "state chosen by the animation" of the controllers (ROM 0x3FA74, 0x3ECE0, 0x3E2C4 ...): the pose sprite's frame indexes a byte table giving the frame the next
 * template's sprite starts with (0xFF = no change of state); the template is entered with that start frame in the low byte of o->initial_frame. */
int player_enter_by_pose_frame(Object *self, OwnerState *o, uint32_t table, uint32_t tpl) {
    uint8_t b = rom8(table + (uint32_t)(int32_t)(int16_t)o->actor->data.sprite_actor.frame_request);
    o->initial_frame = (uint16_t)((o->initial_frame & 0xFF00u) | b);
    if (b == 0xFF) return 0;
    container_enter_template(self, tpl, o);
    return 1;
}

/* y position in the level's reference frame (the anchor of a moving surface is added) in 16.16, as the fall height is measured */
/* y with the anchor added, 16.16 */
static int32_t level_y(const OwnerState *o) { return (int32_t)((uint32_t)o->y + ((uint32_t)(uint16_t)o->anchor->y << 16)); }

/* ROM 0x42EF6: ledges of list b: a box of 0x2C x 0x10 pixels below/around the point the animation frame puts the hand at */
void player_ledge_check_b(OwnerState *o, uint32_t table) {
    uint32_t entry, list;
    int16_t frame, dx, dy, x, y;
    int mirrored = (o->base_attr & 0x800) != 0;
    if (!(gs.player_flags & PLAYER_FLAG_LEDGES_B) || (o->events & EV(0, 1))) return;
    o->events &= ~(uint32_t)EV_LEDGE_B;
    if (!player.pose_sprite) return;
    frame = (int16_t)player.pose_sprite->data.sprite_actor.frame_request;
    if (frame < 0) return;
    entry = table + (uint32_t)(uint16_t)frame * 4;
    if (!rom32(entry)) return;
    dx = (int16_t)rom16(entry); dy = (int16_t)rom16(entry + 2);
    x = (int16_t)((mirrored ? -dx : dx) + (int16_t)(o->x >> 16)); y = (int16_t)(dy + (int16_t)(o->y >> 16));
    list = player.level_hook_b;
    if (!list) return;
    for (; (int16_t)rom16(list) >= 0; list += 6) {
        int16_t ex = (int16_t)rom16(list), ey = (int16_t)rom16(list + 2);
        int16_t left = (int16_t)(ex - 8), top = (int16_t)(ey + 8);
        if (left > x || (int16_t)(left + LEDGE_B_REACH_X) < x || top < y || (int16_t)(top - LEDGE_B_REACH_Y) > y) continue;
        {
            int16_t px = (int16_t)(ex + LEDGE_B_HAND_X), py = ey, sx;
            player.saved_position = ((uint32_t)(uint16_t)px << 16) | (uint16_t)py;
            sx = (int16_t)(mirrored ? px + LEDGE_B_STAND_X : px - LEDGE_B_STAND_X);
            o->events |= EV_LEDGE_B;
            o->x = (int32_t)(((uint32_t)(uint16_t)sx << 16) | ((uint32_t)o->x & 0xFFFF));
            o->y = (int32_t)(((uint32_t)(uint16_t)(int16_t)(py - dy) << 16) | ((uint32_t)o->y & 0xFFFF));
            gs.actor_origin_x = (int16_t)(o->x >> 16); gs.actor_origin_y = (int16_t)(o->y >> 16);
            o->vel_x = 0; o->vel_y = 0;
            if (gs.sfx_enabled) audio_effect_play(SOUND_LEDGE);
            return;
        }
    }
}

/* ---- falling ---- */

static void fall_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x3F842 */
    (void)link;
    o->state_id = 0;
    o->events &= 0xFF9BFFFFu;
    player.fall_mark = (uint32_t)level_y(o);
    player.pose_sprite = container_spawn_in_list_a(self, TPL_FALL_SPRITE, o);
    player.glide_used = 0;
}

/* both ledge lists */
static void fall_ledge_checks(OwnerState *o, uint32_t table) {
    player_ledge_check(o, table);
    player_ledge_check_b(o, table);
}

/* ROM 0x3F896: gravity pulls the player down to a terminal speed; with the action button held (and charges left) the fall is slowed */
static void fall_state_body(OwnerState *o, uint32_t table, int32_t fall_accel, int brake) {
    int gliding = 0;
    if (brake) owner_approach(o, &o->vel_x, 0, FALL_BRAKE_X, 1);
    if (!(o->events & EVENT_BIT_1_6)) {
        if (level_y(o) - (int32_t)player.fall_mark >= FALL_DAMAGE_HEIGHT && (gs.player_flags & PLAYER_FLAG_ACTION) && gs.glide_charges) {
            if (!player.glide_used) { player.glide_used = 1; if (gs.sfx_enabled) audio_effect_play(SOUND_GLIDE); }
            gs.glide_charges--;
            glide_leaves_spawn(1);                                  /* ROM 0x440D0 */
            {                                                       /* ROM 0x3EE68: the second effect, at her position */
                Object *g = world_spawn(TPL_GLIDE_WHIRL);
                if (g) { g->data.container.actor->x = o->x; g->data.container.actor->y = o->y; }
            }
            o->events |= EV_GLIDING; player.fall_mark = (uint32_t)o->y;
            gliding = 1;
        }
    } else gliding = 1;
    if (gliding) {
        player.health = HEALTH_GLIDING;
        owner_approach(o, &o->vel_y, GLIDE_SPEED, GLIDE_ACCEL, 0);
        player_trigger_probe(o);
        if (level_y(o) - (int32_t)player.fall_mark >= GLIDE_RESTART_HEIGHT) { o->events &= ~(uint32_t)EV_GLIDING; player.fall_mark = (uint32_t)o->y; }
        fall_ledge_checks(o, table);
        player_move_standing(o);
        return;
    }
    player.health = HEALTH_HIDDEN;
    owner_approach(o, &o->vel_y, FALL_SPEED, fall_accel, 0);
    player_trigger_probe(o);
    player_move_standing(o);
    if (!(o->events & EV(0, 0)) && (o->events & EV_ON_GROUND) && level_y(o) - (int32_t)player.fall_mark >= FALL_DAMAGE_HEIGHT) {
        player_lose_life();
        o->events |= EV_GROUND_BELOW;
    }
    fall_ledge_checks(o, table);
}

static void fall_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; fall_state_body(o, LEDGE_TABLE_FALL, FALL_ACCEL, 1); }   /* ROM 0x3F896 */

/* the air state that follows a jump (template 0x3F0D0) falls the same way with its own ledge table: init tail 0x3F182, state tail 0x3F1DA */
/* ROM 0x3F182: second air state init: marks the fall height and spawns its sprite */
static void air_next_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    player.fall_mark = (uint32_t)level_y(o);
    player.pose_sprite = container_spawn_in_list_a(self, TPL_AIR_NEXT_SPRITE, o);
    player.glide_used = 0;
}
/* ROM 0x3F1DA: second air state: the common fall body with its own ledge table */
static void air_next_state_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; fall_state_body(o, LEDGE_TABLE_AIR_NEXT, AIR_NEXT_ACCEL, 0);   /* the generated prefix already braked */ }

static void fall_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x3F7CE */
    if (o->events & EV_LEDGE_FOUND) { container_enter_template(self, TPL_LEDGE_GRAB, o); return; }
    if (o->events & EV_LEDGE_B) { container_enter_template(self, TPL_LEDGE_HOP, o); return; }
    if (o->events & EV(0, 0)) { script_run(0x3FE62, self, link, o); return; }   /* fell into deep water */
    if ((o->events & 0x208000u) == 0x208000u) { container_enter_template(self, TPL_HARD_LANDING, o); return; }
    if (o->events & EV_ON_GROUND) container_enter_template(self, TPL_LANDING, o);
}

/* ---- landing ---- */

static void land_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x3FAAC */
    (void)link;
    o->state_id = 0;
    o->events &= ~(uint32_t)EV_LEDGE_B;
    o->vel_x = 0;
    player_play_state_sound(0x33);
    container_spawn_in_list_a(self, TPL_LAND_SPRITE, o);
}

static void land_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; player_move_standing(o); }   /* ROM 0x3FAFE */

static void land_ctrl(Object *self, Object **link, OwnerState *o) {         /* ROM 0x3FA34 */
    (void)link;
    if (!(o->events & EV_ON_GROUND)) { container_enter_template(self, TPL_AIR, o); return; }
    if (o->events & EV_ANIM_END) player_probe_move(o, -7, 0), o->events &= ~(uint32_t)EV(1, 0);   /* ROM 0x3FB04 */
    if (o->events & EV_ANIM_END) { container_enter_template(self, TPL_IDLE, o); return; }
    if (o->events & EV(2, 4)) player_enter_by_pose_frame(self, o, 0x3FB16, 0x3CFA2);
}

/* ---- the jump family (template 0x3F364: a fall that starts with a small probe; hard landing 0x3F5C0 / 0x3F690) ---- */

/* ROM 0x3F3FC (init of 0x3F364): the player is nudged down onto the ground it may be standing on (the probes of a step off an edge) */
static void jump_fall_init_tail(Object *self, Object **link, OwnerState *o) {
    int32_t saved = o->vel_y;
    (void)link;
    o->vel_y = (int32_t)((uint32_t)o->vel_y + 0x120000u);         /* addi.w #0x12,0x2E(a1): the word of the pixels */
    player_trigger_probe(o);
    o->vel_y = (int32_t)(((uint32_t)o->vel_y & 0xFFFF) | ((uint32_t)saved & 0xFFFF0000u));   /* move.w (sp)+,0x2E(a1) */
    player_probe_move(o, 0, 0xA);
    player_probe_move(o, 0, 8);
    player.pose_sprite = container_spawn_in_list_a(self, 0x3F43A, o);
}
static void jump_fall_state_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; fall_state_body(o, LEDGE_TABLE_JUMP_FALL, AIR_NEXT_ACCEL, 0); }   /* ROM 0x3F45E */

/* ROM 0x3F634 (init of 0x3F5C0): the length of the hard landing follows the height of the fall (half the pixels, counted down by the state) */
static void hard_landing_init_tail(Object *self, Object **link, OwnerState *o) {
    uint32_t diff = (uint32_t)(level_y(o) - (int32_t)player.fall_mark);
    (void)link;
    player.fall_mark = (player.fall_mark & 0xFFFF) | ((uint32_t)((uint16_t)(diff >> 16) >> 1) << 16);
    container_spawn_in_list_a(self, 0x3F668, o);
}
static void hard_landing_state_tail(Object *self, Object **link, OwnerState *o) {         /* ROM 0x3F67C */
    int16_t n = (int16_t)((player.fall_mark >> 16) - 1);
    (void)self; (void)link;
    player.fall_mark = (player.fall_mark & 0xFFFF) | ((uint32_t)(uint16_t)n << 16);
    if (n < 0) o->events |= EV(1, 5);
    player_move_standing(o);
}
static void hard_landing_end_init_tail(Object *self, Object **link, OwnerState *o) {      /* ROM 0x3F6D0 (init of 0x3F690) */
    (void)link;
    o->vel_y = 0;
    player_probe_move(o, -5, 0);
    container_spawn_in_list_a(self, 0x3F6F6, o);
}

/* ROM 0x3FB5E / 0x3FBF8: the player pushes the log she is pressed against (template 0x3FB1E starts the push, 0x3FBAC keeps it going) */
static void push_start_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    player.touched_log->events &= ~(uint32_t)EV_LOG_PUSHED;
    o->vel_x = 0;
    container_spawn_in_list_a(self, 0x3FB92, o);
}
/* ROM 0x3FBF8: push init: gives the pushed log its speed in the facing direction */
static void push_init_tail(Object *self, Object **link, OwnerState *o) {
    int32_t v = 0x20000;
    (void)link;
    if (o->base_attr & OWNER_HFLIP) v = -v;
    player.touched_log->vel_x = v;
    container_spawn_in_list_a(self, 0x3FC2A, o);
}

/* ROM 0x3FA74 (controller of the landing template 0x3FA1C): when the animation raised (2, 4) the state follows from the frame of the pose */
static void land_ctrl_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (o->events & EV(2, 4)) player_enter_by_pose_frame(self, o, 0x3FB16, 0x3CFA2);
}

void objscripts_register_player_fall(void) {
    script_register(0x3F3FC, jump_fall_init_tail);
    script_register(0x3F45E, jump_fall_state_tail);
    script_register(0x3F634, hard_landing_init_tail);
    script_register(0x3F67C, hard_landing_state_tail);
    script_register(0x3F6D0, hard_landing_end_init_tail);
    script_register(0x3FB5E, push_start_init_tail);
    script_register(0x3FBF8, push_init_tail);
    script_register(0x3FA74, land_ctrl_tail);
    script_register(ROM_FALL_CTRL, fall_ctrl);
    script_register(ROM_FALL_INIT, fall_init);
    script_register(ROM_FALL_STATE, fall_state);
    script_register(0x3F182, air_next_init_tail);
    script_register(0x3F1DA, air_next_state_tail);
    script_register(ROM_LAND_CTRL, land_ctrl);
    script_register(ROM_LAND_INIT, land_init);
    script_register(ROM_LAND_STATE, land_state);
}
