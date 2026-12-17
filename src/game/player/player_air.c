/* The player's airborne state: template 0x3EFCC (controller 0x3EFE4, init 0x3F02A, state script 0x3F064), the state the player starts a level in,
 * plus the helpers it shares with the other states (ROM 0x3754E, 0x3FC5E, 0x43188). */
#include "level/trigger_lines.h"
#include <stdio.h>
#include "player/player.h"
#include "audio_ctl.h"
#include "collision/ground.h"
#include "collision/slope_query.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_AIR_CTRL = 0x3EFE4, ROM_AIR_INIT = 0x3F02A, ROM_AIR_STATE = 0x3F064,
    TPL_POCAHONTAS_AIR = 0x3F050, TPL_LANDING = 0x3F7B6, TPL_AIR_NEXT = 0x3F0D0,
    EV_GROUND_BELOW = EV(1, 5), EV_TRIGGER_LINE = 1u << 24, TRIGGER_TYPE_CAMERA = 4,
    TRIGGER_ENTRY_BYTES = 10, TRIGGER_END = 0x8000,
    GROUND_PROBE_DEPTH = 0x48, GRAVITY_LOOKAHEAD = 0x1A, SNAP_DISTANCE = 0x0D, LANDED_BITS = 0x240000u
};

/* ROM 0x3754E player_set_camera_anchor (sic): a trial move of the player */
void player_probe_move(OwnerState *o, int16_t dx, int16_t dy) {
    int32_t vx = o->vel_x, vy = o->vel_y;
    if (o->base_attr & 0x800) dx = (int16_t)-dx;
    o->vel_x = (int32_t)((uint32_t)(uint16_t)dx << 16);
    o->vel_y = (int32_t)((uint32_t)(uint16_t)dy << 16);
    player_move_standing(o);
    o->vel_x = vx; o->vel_y = vy;
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x);
    gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}

/* ROM 0x43188: does the box swept by the player's velocity (raised by y_offset) cross a trigger line? Raises `event` when it does,
 * except for camera lines seen by the player itself. Returns the ROM address of the line, 0 = none. */
uint32_t player_trigger_line_find(OwnerState *o, unsigned event, int16_t y_offset) {
    int16_t x0 = (int16_t)(o->x >> 16), x1 = (int16_t)((uint32_t)(o->x + o->vel_x) >> 16);
    int16_t y0 = (int16_t)((o->y >> 16) - y_offset), y1 = (int16_t)((uint32_t)((o->y - ((int32_t)y_offset << 16)) + o->vel_y) >> 16), t;
    uint32_t e = player.trigger_lines;
    o->events &= ~(1u << (event & 31));
    if (x1 < x0) { t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { t = y0; y0 = y1; y1 = t; }
    if (!e) return 0;
    for (; trigger_lines_u16(e) != TRIGGER_END; e += TRIGGER_ENTRY_BYTES) {
        if (x0 < (int16_t)trigger_lines_u16(e) || x1 > (int16_t)trigger_lines_u16(e + 4)) continue;
        if (y0 > (int16_t)trigger_lines_u16(e + 2) || y1 < (int16_t)trigger_lines_u16(e + 2)) continue;
        if (!(trigger_lines_u16(e + 6) == TRIGGER_TYPE_CAMERA && o == player.object)) o->events |= 1u << (event & 31);
        return e;
    }
    return 0;
}

/* ROM 0x3FC5E: refreshes player.trigger_line, the trigger line the player is on (looked up at two heights) */
void player_trigger_probe(OwnerState *o) {
    uint32_t e;
    if (player.trigger_line) return;
    e = player_trigger_line_find(o, 0x18, 0);
    player.trigger_line = e;
    if (e && trigger_lines_u16(e + 6) == TRIGGER_TYPE_CAMERA) { player_water_line_effect(o); return; }
    player.trigger_line = 0;
    player.trigger_line = player_trigger_line_find(o, 0x18, 0x23);
}

/* ROM 0x3F06C */
static void air_look_for_ground(OwnerState *o) {
    SlopeBest best; int32_t vy = o->vel_y;
    slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, (int16_t)(o->x >> 16), (int16_t)((o->y >> 16) + 1), 0, GROUND_PROBE_DEPTH);
    if (best.seg) o->events |= EV_GROUND_BELOW;
    player.trigger_line = 0;
    o->vel_y = (int32_t)((uint32_t)vy + ((uint32_t)GRAVITY_LOOKAHEAD << 16));
    player_trigger_probe(o);
    o->vel_y = vy;
    player_probe_move(o, 0, SNAP_DISTANCE);
    player_probe_move(o, 0, SNAP_DISTANCE);
}

static void air_init(Object *self, Object **link, OwnerState *o) {           /* ROM 0x3F02A */
    (void)link;
    o->events &= 0xFFDBFFFFu;
    o->vel_y = 0;
    container_spawn_in_list_a(self, TPL_POCAHONTAS_AIR, o);
}

static void air_state(Object *self, Object **link, OwnerState *o) {          /* ROM 0x3F064 */
    (void)self; (void)link;
    player_trigger_probe(o);
    player_move_standing(o);
}

static void air_ctrl(Object *self, Object **link, OwnerState *o) {           /* ROM 0x3EFE4 */
    (void)link;
    if (o->events & EV(1, 2)) air_look_for_ground(o);
    if ((o->events & LANDED_BITS) == LANDED_BITS) { container_enter_template(self, TPL_LANDING, o); return; }
    if (o->events & EV(1, 2)) container_enter_template(self, TPL_AIR_NEXT, o);
}

void objscripts_register_player_air(void) {
    script_register(ROM_AIR_CTRL, air_ctrl);
    script_register(ROM_AIR_INIT, air_init);
    script_register(ROM_AIR_STATE, air_state);
}

/* the trigger line the player stands on is a camera line (type 4: slows the walk) */
/* test the controllers repeat: standing on a camera trigger line */
int player_on_camera_line(void) { return player.trigger_line && trigger_lines_u16(player.trigger_line + 6) == TRIGGER_TYPE_CAMERA; }

/* ROM 0x375EC: a sound of the player's state: only while no grab is held (or only a camera line is) and sound is on */
void player_play_state_sound(uint8_t id) {
    if ((!player.trigger_line || player_on_camera_line()) && gs.sfx_enabled) audio_effect_play(id);
}
