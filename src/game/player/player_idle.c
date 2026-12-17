/* The player's idle state: template 0x39BA2 (state script 0x39E36, init 0x39DA8, controller 0x39BBA). The controller is the hub that
 * switches to the other state templates from the control bits the pad code raised. */
#include <stdio.h>
#include "player/player.h"
#include "collision/ground.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "level/trigger_lines.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_IDLE_CTRL = 0x39BBA, ROM_IDLE_INIT = 0x39DA8, ROM_IDLE_STATE = 0x39E36,
    TRIGGER_TYPE_CAMERA = 4, TPL_TIMER = 0x39E24, TPL_POCAHONTAS = 0x39E10,
    LEDGE_TABLE_IDLE = 0x39EF6, LEDGE_TABLE_CTRL = 0x39EBA,
    IDLE_BRAKE = 0x1800, STATE_IDLE = 1, STATE_LEDGE_CLIMB = 0x13, STATE_LEDGE_HANG = 0xD,
    HULL_LEFT = -16, HULL_TOP = -0x30, HULL_RIGHT = 16, HULL_BOTTOM = 0,
    EV_LEDGE_FOUND = EV(0, 1), EV_LEDGE_REACHED = EV(0, 4), EV_STATE_CLEAR_MASK = 0xFFD7FFFFu,
    LEDGE_REACH_X = 0x18, LEDGE_REACH_Y = 0xC, LEDGE_ENTRY_BYTES = 6, HEALTH_HIDDEN = 0xFF
};

/* ROM 0x42D22: the ledge check of the climbing state (state 0x13): like the normal check, but the climbing player is also nudged sideways (1.4 px per
 * frame, in either direction depending on which side of the ledge post it is on) until the post is within reach. */
static void ledge_check_climbing(OwnerState *o, uint32_t table) {
    uint32_t entry, list;
    int16_t frame, d0, d1, d2, d3, d4, d5, reach = 0x18;
    int flip = (o->base_attr & OWNER_HFLIP) != 0;
    o->events &= ~(uint32_t)EV_LEDGE_FOUND;
    if (!player.pose_sprite) return;
    frame = (int16_t)player.pose_sprite->data.sprite_actor.frame_request;
    if (frame < 0) return;
    entry = table + (uint32_t)(uint16_t)frame * 4;
    if (!rom32(entry)) return;
    d0 = (int16_t)rom16(entry); d1 = (int16_t)rom16(entry + 2);
    if (flip) { reach = -0x18; d0 = (int16_t)-d0; }
    d0 = (int16_t)(d0 + (int16_t)(o->x >> 16)); d1 = (int16_t)(d1 + (int16_t)(o->y >> 16));
    list = player.level_hook_a;
    if (!list || (int16_t)rom16(list) < 0) return;
    for (; (int16_t)rom16(list) >= 0; list += LEDGE_ENTRY_BYTES) {
        int16_t ex = (int16_t)rom16(list), ey = (int16_t)rom16(list + 2);
        int hit;
        if ((int16_t)rom16(list + 4) != (flip ? 0 : 1)) continue;
        d2 = (int16_t)(ex - (flip ? -0xC : 0xC)); d4 = ex; d5 = (int16_t)(ey - 0xC); d3 = (int16_t)(ey + 0x4C);   /* first nudge test, ROM 0x42D92 */
        hit = flip ? (d2 >= d0 && d4 < d0) : (d2 <= d0 && d4 > d0);
        hit = hit && d3 >= d1 && d5 < d1;
        if (hit) { o->x += flip ? -0x16000 : 0x16000; gs.actor_origin_x = (int16_t)(o->x >> 16); d0 = (int16_t)(o->x >> 16); }
        else {                                                                      /* second nudge test, ROM 0x42E06 */
            d2 = (int16_t)(ex - (flip ? 0x18 : -0x18)); d4 = d2; d5 = (int16_t)(ey - 0xC); d2 = (int16_t)(d2 - (flip ? 8 : -8)); d3 = (int16_t)(ey + 0x4C);
            hit = flip ? (d2 <= d0 && d4 > d0) : (d2 >= d0 && d4 < d0);
            hit = hit && d3 >= d1 && d5 < d1;
            if (hit) { o->x += flip ? 0x16000 : -0x16000; gs.actor_origin_x = (int16_t)(o->x >> 16); d0 = (int16_t)(o->x >> 16); }
        }
        d2 = ex; d3 = ey; d4 = (int16_t)(d2 + reach); d5 = (int16_t)(d3 - 0xC);                 /* grab test, ROM 0x42E84 */
        hit = flip ? (d2 >= d0 && d4 <= d0) : (d2 <= d0 && d4 >= d0);
        if (hit && d3 >= d1 && d5 <= d1) {
            o->events |= EV_LEDGE_FOUND;
            player.saved_position = ((uint32_t)(uint16_t)d0 << 16) | (uint16_t)d3;
            o->vel_x = 0; o->vel_y = 0;
            if (o->state_id != STATE_LEDGE_HANG) { o->y += (int32_t)((uint32_t)(uint16_t)(d3 - d1) << 16); gs.actor_origin_y = (int16_t)(gs.actor_origin_y + (d3 - d1)); }
            return;
        }
    }
}

/* ROM 0x42BE8 player_state_042BE8: looks for a ledge the player can grab. `table` holds, per animation frame (template +0x18), the offset
 * of the grab hand (dx, dy); the level's ledge list (player.level_hook_a: 6-byte entries x, y, side byte) is searched for an entry within reach.
 * On success the event "ledge found" is raised, the player is moved to the ledge height and the ledge position is kept in saved_position. */
void player_ledge_check(OwnerState *o, uint32_t table) {
    uint32_t entry, list;
    int16_t frame, dx, dy, x0, x1, y0, y1;
    int mirrored = (o->base_attr & OWNER_HFLIP) != 0;
    if (o->state_id == STATE_LEDGE_CLIMB) { ledge_check_climbing(o, table); return; }
    o->events &= ~(uint32_t)EV_LEDGE_FOUND;
    if (!player.pose_sprite) return;
    frame = (int16_t)player.pose_sprite->data.sprite_actor.frame_request;
    if (frame < 0) return;
    entry = table + (uint32_t)(uint16_t)frame * 4;
    if (!rom32(entry)) return;
    dx = (int16_t)rom16(entry); dy = (int16_t)rom16(entry + 2);
    list = player.level_hook_a;
    if (!list) return;
    if (!mirrored) {
        x1 = (int16_t)(dx + (int16_t)(o->x >> 16)); y0 = (int16_t)(dy + (int16_t)(o->y >> 16));
        x0 = (int16_t)(x1 - LEDGE_REACH_X);
    } else {
        x0 = (int16_t)(-dx + (int16_t)(o->x >> 16)); y0 = (int16_t)(dy + (int16_t)(o->y >> 16));
        x1 = (int16_t)(x0 + LEDGE_REACH_X);
    }
    y1 = (int16_t)(y0 + LEDGE_REACH_Y);
    for (; (int16_t)rom16(list) >= 0; list += LEDGE_ENTRY_BYTES) {
        int16_t ex = (int16_t)rom16(list), ey = (int16_t)rom16(list + 2);
        int side = rom8(list + 5) != 0;
        if (side == mirrored) continue;                                  /* entries are tagged with the side the player must face */
        if (x0 < ex && x1 > ex && y0 < ey && y1 > ey) {
            o->events |= EV_LEDGE_FOUND;
            player.saved_position = ((uint32_t)(uint16_t)(mirrored ? x0 : x1) << 16) | (uint16_t)ey;
            o->vel_x = 0; o->vel_y = 0;
            if (o->state_id != STATE_LEDGE_HANG) {
                int16_t d = (int16_t)(ey - y0);
                o->y += (int32_t)((uint32_t)(uint16_t)d << 16);
                gs.actor_origin_y = (int16_t)(gs.actor_origin_y + d);
            }
            return;
        }
    }
}

/* ROM 0x37A7A..: the walking-off-an-edge check (ROM 0x3759C player_state_03759C) is a plain move with the player's standing hull */
void player_move_standing(OwnerState *o) { collision_move_actor(o, HULL_LEFT, HULL_TOP, HULL_RIGHT, HULL_BOTTOM); }

/* ROM 0x39DA8 */
static void idle_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->state_id = STATE_IDLE;
    o->events &= EV_STATE_CLEAR_MASK;
    o->vel_y = 0;
    gs.camera_target_x = (int16_t)player.camera_offset_x; gs.camera_target_y = (int16_t)player.camera_offset_y;
    player.fall_mark &= 0xFFFF;
    container_spawn_in_list_a(self, TPL_TIMER, o);
    player.pose_sprite = container_spawn_in_list_a(self, TPL_POCAHONTAS, o);
    player.health = HEALTH_HIDDEN;
}

/* ROM 0x39E36 */
static void idle_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, 0, IDLE_BRAKE, 1);
    if (o->events & (0x800u | 0x400u)) {                                 /* a direction is held: look for a ledge to grab */
        player_ledge_check(o, LEDGE_TABLE_IDLE);
        if (o->events & EV_LEDGE_FOUND) { o->events &= ~(uint32_t)EV_LEDGE_FOUND; o->events |= EV_LEDGE_REACHED; }
    }
    player_move_standing(o);
}

/* ROM 0x39E80 */
static void idle_health_refill(OwnerState *o) {
    if ((gs.player_flags & 0x100) && gs.health_refill_cheat) { player.health = 8; o->events &= ~(uint32_t)EV(3, 6); }
}

/* ROM 0x39BBA */
static void idle_ctrl(Object *self, Object **link, OwnerState *o) {
    if (o->events & EV(1, 4)) { script_run(0x380DE, self, link, o); return; }            /* a helper object was touched: its sequence starts (never returns) */
    if (gs.player_character_id == 1 && (o->events & EV(1, 3))) script_run(0x5535A, self, link, o);            /* ROM 0x39BD8: the glide effect starts */
    if (o->events & EV(1, 3)) o->events &= ~(uint32_t)EV(1, 3);          /* ROM 0x39EA4 */
    #define GO(tpl) do { container_enter_template(self, (tpl), o); return; } while (0)
    if (player.trigger_line && trigger_lines_u16(player.trigger_line + 6) == TRIGGER_TYPE_CAMERA) {         /* ROM 0x39BF8: standing on a camera line, only these moves */
        if (o->events & EV(1, 5)) GO(0x39FA2);
        if (o->events & EV(0, 4)) GO(0x3A9C0);
        if (o->events & EV(2, 4)) GO(0x3CE46);
        if (o->events & EV(2, 5)) GO(0x3A226);
        return;
    }
    if (o->events & EV(1, 5)) GO(0x39FA2);
    if (o->events & EV(0, 4)) GO(0x3A9C0);
    if (o->events & EV(2, 0)) GO(0x3A6A4);
    if ((o->events & 0x1010u) == 0x1010u) GO(0x3A2AC);
    if (o->events & EV(3, 4)) player_ledge_check(o, LEDGE_TABLE_CTRL);
    if ((o->events & 0x02000010u) == 0x02000010u) GO(0x3A8D4);
    if (o->events & EV(3, 4)) GO(0x3AAF6);
    if (o->events & EV(3, 6)) idle_health_refill(o);
    if (o->events & EV(3, 6)) GO(0x39F32);
    if (o->events & EV(2, 1)) GO(0x3C0FC);
    if (!(o->events & EV(2, 7))) GO(0x3EFCC);
    if (o->events & EV(2, 4)) GO(0x3CE46);
    if (o->events & EV(2, 5)) GO(0x3A226);
    #undef GO
}

void objscripts_register_player_idle(void) {
    script_register(ROM_IDLE_CTRL, idle_ctrl);
    script_register(ROM_IDLE_INIT, idle_init);
    script_register(ROM_IDLE_STATE, idle_state);
}
