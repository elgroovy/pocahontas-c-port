/* Meeko in the water (templates 0x58DD4, 0x58EFA, 0x590C6): he splashes in, is carried along by the current that the water's trigger line
 * gives, and clambers out where there is ground just ahead of him. */
#include "meeko/meeko.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "collision/slope.h"
#include "collision/slope_query.h"
#include "gfx/sprite_task.h"
#include "audio_ctl.h"
#include "level/trigger_lines.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_SWIM = 0x58EFA, TPL_CLIMB_OUT = 0x590C6, TPL_AFTER_A = 0x58864, TPL_AFTER_B = 0x57840,
    TPL_FALL_FIGURE = 0x58EB0, TPL_SWIM_TIMER = 0x58FFC, TPL_SWIM_FIGURE = 0x58FE8, TPL_CLIMB_FIGURE = 0x5915A,
    ROM_ANIM_WAKE = 0x288DA2, WAKE_ATTR = 0x80E0, WAKE_LAYER = 0xC8,
    STATE_IN_WATER = 0x11, SOUND_FALL_IN = 0x25, SOUND_PADDLE = 0x1D,
    LINE_Y = 2, LINE_END = 4, LINE_CURRENT = 8, CURRENT_LEFT = 1, CURRENT_RIGHT = 2,
    SINK_DEPTH = 0x19, SWIM_SPEED = 0x10000, LOOK_AHEAD = 0xD, LOOK_UP = 0x59, LOOK_DEPTH = 0x48, CLIMB_REACH = 0x10, ATTR_HFLIP = 0x800
};

static uint32_t landing_record;     /* -0x6B74 while swimming: the ground found ahead */

/* C only: replaces the pixel part of a 16.16 position */
static void set_pixel(int32_t *v, int16_t px) { *v = (int32_t)(((uint32_t)(uint16_t)px << 16) | ((uint32_t)*v & 0xFFFF)); }
/* C only: the state switch of the controllers (clr.w $5A, then 0x786EE) */
static void change(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

/* ROM 0x58EE0: the wake follows him and stops looping once he has left the water */
static void wake_update(SpriteTask *s) {
    const OwnerState *m = gs.meeko_actor;
    if (m->state_id != STATE_IN_WATER) s->sa.event_bit &= (uint8_t)~SPRITE_TASK_LOOP;
    s->x = (int16_t)(m->x >> 16);
}

static void fall_in_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x58DEC */
    (void)link; if (o->events & EV(1, 2)) change(self, o, TPL_SWIM);
}
static void fall_in_init(Object *self, Object **link, OwnerState *o) {       /* ROM 0x58E08 */
    SpriteTask *wake; int16_t x, y;
    (void)link;
    o->state_id = STATE_IN_WATER;
    o->events &= ~(uint32_t)EV(1, 2);
    o->vel_x = 0; o->vel_y = 0;
    set_pixel(&o->y, (int16_t)((o->y >> 16) + SINK_DEPTH));
    gs.actor_origin_y = (int16_t)(gs.actor_origin_y + SINK_DEPTH);
    x = (int16_t)(o->x >> 16); y = (int16_t)trigger_lines_u16(meeko.trigger_line + LINE_Y);
    effect_splash_spawn(x, y);
    wake = sprite_task_spawn(ROM_ANIM_WAKE, x, y, WAKE_ATTR, WAKE_LAYER);
    if (wake) wake->update = wake_update;
    if (gs.sfx_enabled) audio_effect_play(SOUND_FALL_IN);
    container_spawn_in_list_a(self, TPL_FALL_FIGURE, o);
}
static void fall_in_state(Object *self, Object **link, OwnerState *o) {      /* ROM 0x58EC4 */
    (void)self; (void)link;
    set_pixel(&o->y, (int16_t)(trigger_lines_u16(meeko.trigger_line + LINE_Y) + SINK_DEPTH));
    gs.actor_origin_y = (int16_t)(o->y >> 16);
    meeko_move_hull(o);
}

static void swim_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x58F12, 0x590A8 */
    (void)link;
    if (o->events & EV(1, 3)) {
        o->events &= ~(uint32_t)EV(1, 3);
        if (gs.sfx_enabled) audio_effect_play(SOUND_PADDLE);
    }
    if (o->events & EV(1, 5)) change(self, o, TPL_CLIMB_OUT);
}
static void swim_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x58F3A: faces downstream and sets off */
    uint32_t line = meeko.trigger_line; uint16_t current; int left;
    (void)link;
    o->state_id = STATE_IN_WATER;
    o->events &= ~(uint32_t)(EV(1, 3) | EV(1, 5));
    if (gs.sfx_enabled) audio_effect_play(SOUND_PADDLE);
    current = trigger_lines_u16(line + LINE_CURRENT);
    if (current == CURRENT_LEFT) left = 1;
    else if (current == CURRENT_RIGHT) left = 0;
    else {                                          /* no current: towards the farther end of the line */
        int16_t x = (int16_t)(o->x >> 16);
        left = !((int16_t)((int16_t)trigger_lines_u16(line + LINE_END) - x) < (int16_t)(x - (int16_t)trigger_lines_u16(line)));
    }
    if (left) o->base_attr |= ATTR_HFLIP; else o->base_attr &= (uint16_t)~ATTR_HFLIP;
    o->vel_x = left ? -SWIM_SPEED : SWIM_SPEED; o->vel_y = 0;
    container_spawn_in_list_a(self, TPL_SWIM_TIMER, o);
    container_spawn_in_list_a(self, TPL_SWIM_FIGURE, o);
}
static void swim_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x5900E: looks for ground just ahead */
    SlopeBest best; SurfaceHit hit; int16_t x, y;
    (void)self; (void)link;
    set_pixel(&o->y, (int16_t)(trigger_lines_u16(meeko.trigger_line + LINE_Y) + SINK_DEPTH));
    gs.actor_origin_y = (int16_t)(o->y >> 16);
    x = (int16_t)((o->x >> 16) + ((o->base_attr & ATTR_HFLIP) ? -LOOK_AHEAD : LOOK_AHEAD));
    y = (int16_t)((o->y >> 16) - LOOK_UP);
    slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, y, 0, LOOK_DEPTH);
    collision_surface_query(&best, &hit, x, y, 0, LOOK_DEPTH, o->group_bit);
    if (best.seg && !(best.seg >> 24) && hit.kind == SURFACE_HIT_NONE) {
        landing_record = best.seg;
        o->events |= EV(1, 5);
    }
    meeko_move_hull(o);
}

/* ROM 0x5916E: stands him on the ground found, a little further on */
static void climb_onto_ground(OwnerState *o) {
    int16_t x = (int16_t)((o->x >> 16) + ((o->base_attr & ATTR_HFLIP) ? -CLIMB_REACH : CLIMB_REACH));
    collision_actor_stand_on_slope(o, landing_record, (int16_t)(x - slope_i16(landing_record, SLOPE_X0)));
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x);
    gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}
static void climb_out_ctrl(Object *self, Object **link, OwnerState *o) {     /* ROM 0x590DE */
    (void)link;
    if (o->events & EV(0, 5)) { change(self, o, TPL_AFTER_A); return; }
    if (o->events & EV(1, 2)) { climb_onto_ground(o); change(self, o, TPL_AFTER_B); }
}
static void climb_out_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x5911E */
    (void)link;
    o->state_id = 0;
    meeko.in_play = 1;
    o->events &= ~(uint32_t)(EV(0, 4) | EV(1, 2));
    o->vel_x = 0;
    container_spawn_in_list_a(self, TPL_CLIMB_FIGURE, o);
}

void objscripts_register_meeko_swim(void) {
    script_register(0x58DEC, fall_in_ctrl);   script_register(0x58E08, fall_in_init);   script_register(0x58EC4, fall_in_state);
    script_register(0x58F12, swim_ctrl);      script_register(0x58F3A, swim_init);      script_register(0x5900E, swim_state);
    script_register(0x590DE, climb_out_ctrl); script_register(0x5911E, climb_out_init);
}
