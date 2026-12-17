#include "object/scripts/scripts.h"
#include "meeko/meeko.h"
#include "object/world.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "player/player.h"
#include "player/player_states.h"
#include "collision/ground.h"
#include "collision/slope.h"
#include "gfx/fade.h"
#include "audio_ctl.h"
#include "core/random.h"
#include "input/pad.h"
#include "text/text.h"
#include "game.h"
#include <stdio.h>

MeekoVars meeko;

enum {
    ROM_PAUSE_MESSAGE = 0x129E8,
    TPL_MEEKO_GROUP = 0x56ACA, TPL_PLAYING = 0x56B84, TPL_TIMER = 0x56B72, TPL_CAMERA = 0x56CDE,
    ROM_ENTER_INIT = 0x56B3C, ROM_PLAYING_CTRL = 0x56B9C, ROM_PLAYING_INIT = 0x56CA2,
    CHARACTER_MEEKO = 2, CHARACTER_POCAHONTAS = 1, EV_SWITCH = OWNER_EVENT_BYTE_BIT(0, 7), EV_ON_GROUND = OWNER_EVENT_BYTE_BIT(2, 7), EV_C = 0x20, EV_START = 0x80,
    EV_POCAHONTAS_RELEASE = 0x800000, STATE_POCAHONTAS_CARRIED = 0x16, EVENT_CONTROL_MASK = 0xFFFFF000u,
    APPEAR_X = 0x890, APPEAR_Y = 0xFF00, APPEAR_VEL_Y = 0xFFF60000, SOUND_SWITCH = 0xB7, LEVEL_WITH_LOCKED_START = 4,
    HULL_LEFT = -16, HULL_TOP = -16, HULL_RIGHT = 16, HULL_BOTTOM = 0
};

/* ROM 0x56A9A (with 0x42A36: stores the lists, clears previous_x) */
Object *meeko_spawn(uint32_t climb_list, uint32_t wall_list, int16_t x, int16_t y, uint16_t attr) {
    Object *g; OwnerState *o;
    meeko.climb_list = climb_list; meeko.wall_list = wall_list; meeko.previous_x = 0;
    g = world_spawn(TPL_MEEKO_GROUP);
    if (!g) return 0;
    o = g->data.container.actor;
    o->base_attr |= attr;
    o->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)o->y & 0xFFFF));
    return g;
}

/* ---- template 0x56B02: enter (init tail 0x56B3C; the generated controller enters 0x56B84 on the enter event) ---- */
/* ROM 0x56B3C: Meeko's entry init: makes him the controlled character and the level's kept actor, starts the timer */
static void enter_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->character_id = CHARACTER_MEEKO; gs.player_character_id = CHARACTER_MEEKO;
    gs.meeko_actor = o;
    o->input_locked = 0; o->cull_flags = OWNER_CULL_NEVER;
    container_spawn_in_list_a(self, TPL_TIMER, o);
}

/* ---- template 0x56B84: playing ---- */
static void playing_init(Object *self, Object **link, OwnerState *o) {       /* ROM 0x56CA2 */
    (void)link;
    o->input_locked = 0;
    if (gs.level_number == LEVEL_WITH_LOCKED_START) o->input_locked = 1;
    collision_actor_attach_below(o);
    container_spawn_in_list_a(self, TPL_CAMERA, o);
    meeko.in_play = 1;
}

/* Level 1: the first time the player gets far enough Meeko is put at his tree (flag set by the level script) */
/* puts him at his tree the first time */
static void appear_at_tree(OwnerState *o) {
    o->events &= ~(uint32_t)EV_ON_GROUND;
    o->vel_y = (int32_t)APPEAR_VEL_Y;
    collision_move_actor(o, HULL_LEFT, HULL_TOP, HULL_RIGHT, HULL_BOTTOM);
    o->vel_x = 0; o->vel_y = 0;
    o->x = (int32_t)(((uint32_t)APPEAR_X << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)APPEAR_Y << 16) | ((uint32_t)o->y & 0xFFFF));
    gs.actor_origin_x = (int16_t)APPEAR_X; gs.actor_origin_y = (int16_t)APPEAR_Y;
    meeko.appear_pending = 0;
}

static void playing_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x56B9C */
    (void)link;
    player_read_pad(o);
    if (o->events & EV_SWITCH) { container_enter_template(self, meeko.next_state_tpl, o); return; }
    if (meeko.appear_pending) appear_at_tree(o);
    if (!player.switch_lock && gs.fade_done[FADE_TO_SHADOW] && (o->events & EV_C) && gs.player_character_id != CHARACTER_POCAHONTAS) {
        if (random_below(4) == 1 && gs.sfx_enabled) audio_effect_play(SOUND_SWITCH);
        meeko.in_play = 0;
        gs.player_character_id = CHARACTER_POCAHONTAS;
        pad[0].pressed &= 0xFF00; pad[1].pressed &= 0xFF00;    /* ROM 0x56C5A: clr.b of both pressed bytes */
        o->events &= EVENT_CONTROL_MASK;
        if (player.object->state_id == STATE_POCAHONTAS_CARRIED) player.object->events |= EV_POCAHONTAS_RELEASE;
    }
    if (o->events & EV_START) text_message_show(ROM_PAUSE_MESSAGE);                  /* ROM 0x56C80: Meeko's Start shows the pause box */
}

/* ---- idle (template 0x56F18) ---- */
enum { ROM_IDLE_INIT = 0x57018, ROM_IDLE_STATE = 0x57126, IDLE_LAYER = 0x8A, GROUND_TAG_MOVING_GRAB = 2,
       TPL_IDLE_A = 0x570BC, TPL_IDLE_B = 0x570D0, TPL_IDLE_C = 0x570E4, TPL_IDLE_ON_SURFACE = 0x570F8,
       IDLE_SOUND_DELAY_BASE = 0x78, IDLE_SOUND_DELAY_RANGE = 0x258, IDLE_SOUND_REPEAT_BASE = 0x3C, IDLE_SOUND_REPEAT_RANGE = 0x12C, IDLE_SOUND_FIRST = 0x1A,
       VIEW_WIDTH_PLUS = 0x150, VIEW_LEFT_MARGIN = -16, VIEW_HEIGHT = 0xF0 };

static void idle_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x57018 */
    uint32_t tpl;
    (void)link;
    o->layer = IDLE_LAYER;
    if ((o->ground_ref >> SLOPE_TAG_SHIFT) == GROUND_TAG_MOVING_GRAB) tpl = TPL_IDLE_ON_SURFACE;
    else { unsigned r = random_below(2); tpl = r == 2 ? TPL_IDLE_C : r == 1 ? TPL_IDLE_B : TPL_IDLE_A; }
    container_spawn_in_list_a(self, tpl, o);
    meeko.idle_sound_timer = (uint16_t)(random_below(IDLE_SOUND_DELAY_RANGE) + IDLE_SOUND_DELAY_BASE);
}

/* ROM 0x57126: while on screen Meeko makes a sound now and then */
static void idle_state_tail(Object *self, Object **link, OwnerState *o) {
    int16_t dx = (int16_t)((o->x >> 16) - gs.camera_x), dy = (int16_t)((o->y >> 16) - gs.camera_y);
    (void)self; (void)link;
    if (dx >= VIEW_WIDTH_PLUS || dx <= VIEW_LEFT_MARGIN || dy >= VIEW_HEIGHT || dy < 0) return;
    if ((int16_t)--meeko.idle_sound_timer >= 0) return;
    if (gs.sfx_enabled) audio_effect_play((uint8_t)(IDLE_SOUND_FIRST + random_below(2)));
    meeko.idle_sound_timer = (uint16_t)(random_below(IDLE_SOUND_REPEAT_RANGE) + IDLE_SOUND_REPEAT_BASE);
}

void objscripts_register_meeko(void) {
    objscripts_register_meeko_states(); objscripts_register_meeko_swim(); objscripts_register_meeko_carry();
    script_register(ROM_IDLE_INIT, idle_init);
    script_register(ROM_IDLE_STATE, idle_state_tail);
    script_register(ROM_ENTER_INIT, enter_init);
    script_register(ROM_PLAYING_INIT, playing_init);
    script_register(ROM_PLAYING_CTRL, playing_ctrl);
}
