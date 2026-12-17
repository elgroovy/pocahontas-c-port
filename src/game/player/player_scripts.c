/* Scripts of the player's top level state templates (ROM 0x379FC "enter" template, 0x37A7A "playing" template). */
#include "gfx/fade.h"
#include <stdio.h>
#include <stdlib.h>
#include "player/player.h"
#include "player/player_states.h"
#include "audio_ctl.h"
#include "core/random.h"
#include "input/pad.h"
#include "object/object.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "meeko/meeko.h"
#include "game.h"

enum {
    TPL_PLAYING = 0x37A7A, TPL_TIMER_TRIGGER = 0x37A68, TPL_CAMERA_CONTROLLER = 0x37C5A,
    ROM_ENTER_CTRL = 0x37A14, ROM_ENTER_INIT = 0x37A30, ROM_PLAYING_INIT = 0x37C32, ROM_PLAYING_CTRL = 0x37A92,
    EV_ENTER = OWNER_EVENT_BYTE_BIT(1, 3), EV_STATE_SWITCH = OWNER_EVENT_BYTE_BIT(0, 6), EV_PRESSED_FLAG = OWNER_EVENT_BYTE_BIT(1, 0), EV_BIT_2_4 = OWNER_EVENT_BYTE_BIT(2, 4),
    EV_BIT_2_7 = OWNER_EVENT_BYTE_BIT(2, 7), EV_START = 0x80, EV_C = 0x20, EV_UP = 0x100, EV_WORD_BIT16 = 0x10000,
    RESPAWN_X_LIMIT = 0x19A0, RESPAWN_X = 0x19A0, RESPAWN_Y = 0x730, CHARACTER_SECOND = 2
};

/* ---- template 0x379FC: enters the playing template once the init has run ---- */
/* ROM 0x37A14: level entry controller: switches to the playing state on the enter event */
static void enter_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_ENTER) container_enter_template(self, TPL_PLAYING, o); }

static void enter_init(Object *self, Object **link, OwnerState *o) {         /* ROM 0x37A30 */
    (void)link;
    o->events &= ~(uint32_t)EV_ENTER;
    o->character_id = 1; gs.player_character_id = 1;
    player.object = o;
    o->input_locked = 0; o->cull_flags = OWNER_CULL_NEVER;
    container_spawn_in_list_a(self, TPL_TIMER_TRIGGER, o);
}

/* ---- template 0x37A7A: the playing state ---- */
static void playing_init(Object *self, Object **link, OwnerState *o) {       /* ROM 0x37C32 */
    (void)link;
    o->input_locked = 0; o->events &= 0xFFFFF000u;
    collision_actor_attach_below(o);                                         /* ROM 0x5DE30 */
    container_spawn_in_list_a(self, TPL_CAMERA_CONTROLLER, o);
}

/* ROM 0x6154A (level 1 hook): the player is drawn with the high priority bit while standing inside one of the zones {x1, y1, x2, y2} of player.priority_zone_list
 * (sorted by x1, 0x8000 ends); the bit is cleared otherwise. */
static void player_priority_zone_update(OwnerState *o) {
    uint32_t z = player.priority_zone_list;
    int16_t x = (int16_t)((o->x >> 16) + o->anchor->x), y = (int16_t)((o->y >> 16) + o->anchor->y);
    o->base_attr &= 0x7FFF;
    if (!z) return;
    for (z &= 0xFFFFFF; rom16(z) != 0x8000; z += 8) {
        if (x < (int16_t)rom16(z)) return;
        if (x >= (int16_t)rom16(z + 4) || y < (int16_t)rom16(z + 2) || y >= (int16_t)rom16(z + 6)) continue;
        o->base_attr |= 0x8000; return;
    }
}

/* states that keep the pressed buttons */
static int state_keeps_pressed(unsigned s) { return s == 1 || s == 0x1C || s == 2 || s == 0x1B || s == 4 || s == 0x17 || s == 0x1A || s == 0x1D; }

static void playing_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x37A92 */
    (void)link;
    if (player.respawn_requested) {                                                  /* respawn request */
        player.respawn_requested = 0;
        if ((int16_t)((o->x >> 16) + o->anchor->x) <= RESPAWN_X_LIMIT) {
            o->events &= ~(uint32_t)EV_BIT_2_7;
            o->vel_y = (int32_t)0xFFF60000;
            player_move_standing(o);                                                      /* ROM 0x3759C */
            o->vel_x = 0; o->vel_y = 0;
            o->x = (int32_t)(((uint32_t)RESPAWN_X << 16) | ((uint32_t)o->x & 0xFFFF));
            o->y = (int32_t)(((uint32_t)RESPAWN_Y << 16) | ((uint32_t)o->y & 0xFFFF));
            gs.actor_origin_x = RESPAWN_X; gs.actor_origin_y = RESPAWN_Y;
        }
    }
    player_read_pad(o);
    if (o->events & EV_STATE_SWITCH) { container_enter_template(self, player.next_state_tpl, o); return; }
    player_priority_zone_update(o);
    o->base_attr |= player.forced_attr;
    if (!o->input_locked && player.health == 8) player_full_health_reached();
    if (state_keeps_pressed(o->state_id)) {
        if (player.press_latch || (o->events & EV_WORD_BIT16)) { player.press_latch = 1; o->events &= ~(uint32_t)EV_BIT_2_4; o->events |= EV_PRESSED_FLAG; }
    } else { player.press_latch = 0; o->events &= ~(uint32_t)EV_PRESSED_FLAG; }
    if (!player.switch_lock && gs.fade_done[FADE_TO_SHADOW] && !(o->events & EV_UP) && (o->events & EV_C) && gs.player_character_id != CHARACTER_SECOND) {
        if (random_below(4) == 1 && gs.sfx_enabled) audio_effect_play(0x1C);
        gs.player_character_id = CHARACTER_SECOND;
        pad[0].pressed &= (uint16_t)~0xFF; pad[1].pressed &= (uint16_t)~0xFF;
        o->events &= 0xFFFFF000u;
    }
    if ((o->events & EV_START) && player.helper_kind == 0xFF) { gs.pause_requested = 1; player.switch_lock++; }
}

void objscripts_register_player(void) {
    objscripts_register_player_states();                                   /* data driven states first: the hand written ones below override them */
    objscripts_register_meeko();                                           /* after the generated states, before nothing else needs it */
    script_register(ROM_ENTER_CTRL, enter_ctrl);
    script_register(ROM_ENTER_INIT, enter_init);
    script_register(ROM_PLAYING_INIT, playing_init);
    script_register(ROM_PLAYING_CTRL, playing_ctrl);
    objscripts_register_player_idle();
    objscripts_register_player_streaks();
    objscripts_register_player_tails();
    objscripts_register_player_water();
    objscripts_register_player_helpers();
    objscripts_register_player_hit();
    objscripts_register_player_air();
    objscripts_register_player_fall();
    objscripts_register_player_walk();
    objscripts_register_player_crouch();
    objscripts_register_player_run();
}
