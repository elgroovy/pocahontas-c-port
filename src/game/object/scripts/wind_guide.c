/* The wind guide of level 1: leaves carried by the wind that fly in around Pocahontas and point the way (spawn group 0x553C2 and its chain of
 * containers, ROM 0x55404..0x56398), and the waypoint task that picks where they point (ROM 0x55F82). Each container is one figure of the
 * flight: its init script spawns a leaf sprite, its controller enters the next figure when the sprite's animation raises an event. */
#include "object/scripts/scripts.h"
#include "object/script.h"
#include "object/actor_group.h"
#include "object/types/spawn_group.h"
#include "core/frame_task.h"
#include "meeko/meeko.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    /* the figures of the flight */
    FIGURE_ARRIVE = 0x55566, FIGURE_FIRST_LOOP = 0x55636, FIGURE_TO_TARGET = 0x557FC, FIGURE_RISE = 0x5587E, FIGURE_CIRCLE_TARGET = 0x55914,
    FIGURE_BLOW = 0x559B4, FIGURE_BLOW_BACK = 0x55A1E, FIGURE_BLOW_END = 0x55A72, FIGURE_FOLLOW = 0x55AE0, FIGURE_FOLLOW_TARGET = 0x55BDA,
    FIGURE_FOLLOW_TARGET_TURN = 0x55CCA, FIGURE_FOLLOW_TURN = 0x55D24, FIGURE_LEAVE = 0x55DFA, FIGURE_TO_WAYPOINT = 0x5605A,
    FIGURE_AT_WAYPOINT = 0x562EA,
    /* leaf sprites */
    LEAF_55EA6 = 0x55EA6, LEAF_55ECE = 0x55ECE, LEAF_55EE2 = 0x55EE2, LEAF_55EF6 = 0x55EF6, LEAF_55F0A = 0x55F0A, LEAF_55F1E = 0x55F1E,
    LEAF_55F32 = 0x55F32, LEAF_55F46 = 0x55F46, LEAF_55F5A = 0x55F5A, LEAF_55F6E = 0x55F6E,
    LEAF_POINT_A = 0x5628C, LEAF_POINT_B = 0x56278, LEAF_POINT_C = 0x562A0,
    ROM_DIRECTIONS = 0x5639A, DIRECTION_SIZE = 16,
    SCRIPT_GROUP_END = 0x77524,
    CHARACTER_WIND = 5, CHARACTER_TARGET = 1, CHARACTER_BLOW_A = 6, CHARACTER_BLOW_B = 0xF, TARGET_GROUP = 5,
    WIND_RUNNING_BIT = 1 << 28, WIND_BLOWN_BIT = 0x10,
    ATTR_HFLIP = 0x800, ATTR_VFLIP = 0x1000,
    WAYPOINT_END = 0x8000, WAYPOINT_REACH = 0x3C, WAYPOINT_PERIOD = 0x14, WAYPOINT_PRIORITY = 0x4000,
    NEAR_WAYPOINT = 0x1E, SOUND_GUST = 0x18, SOUND_POINT = 0x53
};

/* plays an effect unless sound is off */
static void sound(uint8_t id) { if (gs.sfx_enabled) audio_effect_play(id); }
/* the next figure starts its sprite from the first frame */
static void restart(OwnerState *o) { o->initial_frame = 0; }
/* spawns one leaf sprite for the current figure */
static void leaf(Object *self, uint32_t tpl, OwnerState *o) { container_spawn_in_list_a(self, tpl, o); }

/* C only: the two signed words of an actor's world position as the 68000 adds them (position + anchor in the high word) */
static int32_t world_x_of(const OwnerState *a) { return (int32_t)((uint32_t)a->x + ((uint32_t)(uint16_t)a->anchor->x << 16)); }
static int32_t world_y_of(const OwnerState *a) { return (int32_t)((uint32_t)a->y + ((uint32_t)(uint16_t)a->anchor->y << 16)); }

/* C only: moves the leaf a 2^-shift part of the way to (x, y) */
static void approach(OwnerState *o, int32_t x, int32_t y, int shift) {
    o->x += (int32_t)((uint32_t)x - (uint32_t)o->x) >> shift;
    o->y += (int32_t)((uint32_t)y - (uint32_t)o->y) >> shift;
}

/* C only: follows an actor at the wind's offset */
static void follow(OwnerState *o, const OwnerState *a, int shift) {
    approach(o, (int32_t)((uint32_t)world_x_of(a) - (uint32_t)gs.wind_offset_x), (int32_t)((uint32_t)world_y_of(a) - (uint32_t)gs.wind_offset_y), shift);
}

/* C only: the camera corner plus the wind's offset */
static int32_t screen_x(void) { return (int32_t)(((uint32_t)gs.camera_x << 16) + (uint32_t)gs.wind_offset_x); }
static int32_t screen_y(void) { return (int32_t)(((uint32_t)gs.camera_y << 16) + (uint32_t)gs.wind_offset_y); }

/* C only: both distances within 32 pixels (16.16) */
static int within_32(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    int32_t dx = (int32_t)((uint32_t)ax - (uint32_t)bx), dy = (int32_t)((uint32_t)ay - (uint32_t)by);
    if (dx < 0) dx = (int32_t)(0u - (uint32_t)dx);
    if (dy < 0) dy = (int32_t)(0u - (uint32_t)dy);
    return dx <= 0x200000 && dy <= 0x200000;
}

/* ROM 0x554CE: the leaves have arrived: they head below Pocahontas */
static void arrive(OwnerState *o) {
    gs.wind_kind = 1;
    o->events |= EV(1, 5);
    gs.wind_offset_x = 0;
    gs.wind_offset_y = 0x280000;
}

/* ROM 0x554EC: the leaves have reached their target; what it is decides what the wind does next */
static void target_reached(OwnerState *o) {
    OwnerState *target = gs.wind_target;
    o->events |= EV(1, 5);
    gs.wind_kind = 0;
    if (!target || !(target->group_bit & (1u << TARGET_GROUP))) return;
    if (target->character_id == CHARACTER_BLOW_A) {
        gs.wind_kind = CHARACTER_BLOW_A; gs.wind_offset_x = 0; gs.wind_offset_y = 0;
    } else if (target->character_id == CHARACTER_BLOW_B) {
        gs.wind_kind = CHARACTER_BLOW_B;
        if (target->state_id != 1) return;
        gs.level_event_flags |= WIND_BLOWN_BIT;
        gs.wind_offset_x = -0x100000; gs.wind_offset_y = 0x280000;
    }
}

/* ROM 0x55484: callback over the target group: keeps the last one of character 1 that is on screen */
static void pick_target(OwnerState *a) {
    int16_t x, y;
    if (a->character_id != CHARACTER_TARGET) return;
    x = (int16_t)((int16_t)(a->x >> 16) + a->anchor->x - gs.camera_x);
    if (x < 0) return;
    y = (int16_t)((int16_t)(a->y >> 16) + a->anchor->y - gs.camera_y);
    if (y < 0 || x > 0x140 || y > 0xF0) return;
    gs.wind_target = a;
}

static void wind_init(Object *self, Object **link, OwnerState *o) {                                      /* ROM 0x55404 */
    OwnerState *a, *next;
    (void)self; (void)link;
    o->character_id = CHARACTER_WIND;
    gs.wind_offset_x = gs.wind_offset_y = 0; gs.wind_counter = 0; gs.wind_turned = 0;
    o->cull_flags = OWNER_CULL_NEVER;
    gs.level_event_flags |= (uint32_t)WIND_RUNNING_BIT;
    o->x = (int32_t)((uint32_t)gs.camera_x << 16); o->y = (int32_t)((uint32_t)gs.camera_y << 16);
    gs.wind_target = 0;
    for (a = actor_group_first(TARGET_GROUP); a; a = next) { next = a->group_next; pick_target(a); }    /* ROM 0x7749C */
    o->base_attr ^= ATTR_HFLIP;
}

static void arrive_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x5557E */
    (void)link;
    if (o->events & EV(0, 0)) { restart(o); container_enter_template(self, FIGURE_FOLLOW, o); }
    else if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, gs.wind_target ? FIGURE_TO_TARGET : FIGURE_TO_WAYPOINT, o); }
}
static void arrive_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x555D4 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); leaf(self, LEAF_55F46, o);
}
static void arrive_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; follow(o, player.object, 4); }   /* ROM 0x555F2 */

static void first_loop_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x5564E */
    (void)link; if (o->events & EV(1, 5)) { restart(o); container_enter_template(self, FIGURE_ARRIVE, o); }
}
static void first_loop_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x5566A */
    (void)link;
    leaf(self, LEAF_55EE2, o);
    o->events &= ~(uint32_t)EV(1, 5);
    gs.wind_offset_x = 0x100000; gs.wind_offset_y = 0x80000;
    sound(SOUND_GUST);
}
static void first_loop_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x556AE, 0x556F6 */
    (void)self; (void)link;
    follow(o, player.object, 3);
    if (within_32((int32_t)((uint32_t)o->x + (uint32_t)gs.wind_offset_x), (int32_t)((uint32_t)o->y + (uint32_t)gs.wind_offset_y),
                  world_x_of(player.object), world_y_of(player.object))) arrive(o);
}

static void to_target_ctrl(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x55814 */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_RISE, o); }
}
static void to_target_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x55830 */
    const OwnerState *target = gs.wind_target;
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    if (target && (int16_t)((int16_t)(o->x >> 16) + o->anchor->x) >= (int16_t)((int16_t)(target->x >> 16) + target->anchor->x)) {
        o->base_attr ^= ATTR_HFLIP; gs.wind_turned = 1;
    }
    leaf(self, LEAF_55F5A, o);
}

static void rise_ctrl(Object *self, Object **link, OwnerState *o) {                                      /* ROM 0x55896 */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_CIRCLE_TARGET, o); }
}
static void rise_init(Object *self, Object **link, OwnerState *o) {                                      /* ROM 0x558B2 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); leaf(self, LEAF_55EF6, o);
}
static void rise_state(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x558D0 */
    (void)self; (void)link; if (gs.wind_target) follow(o, gs.wind_target, 2);
}

static void circle_target_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x5592C */
    (void)link; if (o->events & EV(1, 5)) { restart(o); container_enter_template(self, FIGURE_BLOW, o); }
}
static void circle_target_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x55948 */
    (void)link; o->events &= ~(uint32_t)(EV(1, 5) | EV(1, 2)); leaf(self, LEAF_55F1E, o);
}
/* ROM 0x5596C, 0x5574E: the distance test compares the whole-pixel words with 0x200000, so it always passes */
static void circle_target_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (gs.wind_target) follow(o, gs.wind_target, 2);
    target_reached(o);
}

static void blow_ctrl(Object *self, Object **link, OwnerState *o) {                                      /* ROM 0x559CC */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_BLOW_BACK, o); }
}
static void blow_init(Object *self, Object **link, OwnerState *o) {                                      /* ROM 0x559E8 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); leaf(self, LEAF_55F0A, o); sound(SOUND_GUST);
}
static void idle_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }  /* ROM 0x55A1C, 0x55A70, 0x55ADE */

static void blow_back_ctrl(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x55A36 */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_FOLLOW_TARGET, o); }
}
static void blow_back_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x55A52 */
    (void)link; leaf(self, LEAF_55EA6, o); o->base_attr ^= ATTR_HFLIP;
}

static void blow_end_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x55A8A */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_LEAVE, o); }
}
static void blow_end_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x55AA6 */
    (void)link;
    leaf(self, LEAF_55EA6, o);
    if (gs.wind_kind == CHARACTER_BLOW_A && gs.leaf_platform) gs.leaf_platform->events |= EV(0, 2);     /* the gust shakes the leaf platform */
    if (gs.wind_turned != 1) o->base_attr ^= ATTR_HFLIP;
}

static void follow_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x55AF8 */
    (void)link;
    if ((o->events & (EV(1, 6) | EV(1, 2))) == (EV(1, 6) | EV(1, 2))) { restart(o); container_enter_template(self, FIGURE_LEAVE, o); }
    else if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_FOLLOW_TURN, o); }
}
static void follow_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x55B32, 0x55B8C */
    (void)link;
    o->events &= ~(uint32_t)(EV(1, 2) | EV(1, 6) | EV(0, 0));
    if (gs.wind_counter == 0) leaf(self, LEAF_55F46, o);
    if (gs.wind_counter == 1) { o->base_attr ^= ATTR_HFLIP; leaf(self, LEAF_55ECE, o); o->events |= EV(1, 6); }
}
static void follow_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; follow(o, player.object, 4); }   /* ROM 0x55B48, 0x55DB6 */

static void follow_target_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x55BF2 */
    (void)link;
    if ((o->events & (EV(1, 6) | EV(1, 2))) == (EV(1, 6) | EV(1, 2))) { restart(o); container_enter_template(self, FIGURE_BLOW_END, o); }
    else if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_FOLLOW_TARGET_TURN, o); }
}
static void follow_target_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x55C2C, 0x55C82 */
    (void)link;
    o->events &= ~(uint32_t)(EV(1, 2) | EV(1, 6));
    if (gs.wind_counter == 0) { o->base_attr ^= ATTR_HFLIP; leaf(self, LEAF_55F32, o); }
    if (gs.wind_counter == 1) { o->base_attr ^= ATTR_HFLIP; o->events |= EV(1, 6) | EV(1, 2); gs.wind_counter = 0; }
}
static void follow_target_state(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x55C3E */
    (void)self; (void)link; if (gs.wind_target) follow(o, gs.wind_target, 4);
}

static void follow_target_turn_ctrl(Object *self, Object **link, OwnerState *o) {                        /* ROM 0x55CE2 */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_FOLLOW_TARGET, o); }
}
static void follow_target_turn_init(Object *self, Object **link, OwnerState *o) {                        /* ROM 0x55CFE */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); gs.wind_counter++; leaf(self, LEAF_55F46, o);
}

static void follow_turn_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x55D3C */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_FOLLOW, o); }
}
static void follow_turn_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x55D58 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    if (gs.wind_counter == 0) { o->base_attr ^= ATTR_HFLIP; leaf(self, LEAF_55F6E, o); }
    if (gs.wind_counter == 1) { leaf(self, LEAF_55F46, o); gs.wind_counter = -1; }
    gs.wind_counter++;
}

static void leave_ctrl(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x55E12 */
    if (o->events & EV(1, 6)) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void leave_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x55E22 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 6);
    o->base_attr = (uint16_t)((o->base_attr | ATTR_HFLIP) & ~ATTR_VFLIP);
    leaf(self, LEAF_55F46, o);
}
/* ROM 0x55E4C: once the camera's right edge is past the leaves they are done; they keep drifting to the right meanwhile */
static void leave_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if ((int16_t)(gs.camera_x + 0x140) <= (int16_t)(o->x >> 16) && !(o->events & EV(1, 6))) {
        o->events |= EV(1, 6);
        gs.level_event_flags &= ~(uint32_t)WIND_RUNNING_BIT;
    }
    approach(o, (int32_t)((uint32_t)(uint16_t)(gs.camera_x + 0x160) << 16), (int32_t)((uint32_t)(uint16_t)(gs.camera_y + 0x50) << 16), 3);
}

static void to_waypoint_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x56072 */
    (void)link;
    if (o->events & EV(1, 7)) { restart(o); container_enter_template(self, FIGURE_LEAVE, o); }
    else if (o->events & EV(1, 5)) { restart(o); container_enter_template(self, FIGURE_AT_WAYPOINT, o); }
}

/* ROM 0x560A8: picks one of twelve directions towards the next waypoint; the direction record (0x5639A) gives where the leaves fly
 * on the screen, how they are flipped and where they start */
static void to_waypoint_init(Object *self, Object **link, OwnerState *o) {
    int16_t dx, dy; int index = 0; uint32_t rec;
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    o->cull_flags = OWNER_CULL_NEVER;
    o->events &= ~(uint32_t)(EV(1, 5) | EV(1, 7));
    leaf(self, LEAF_55F46, o);
    dx = (int16_t)(rom16(gs.wind_waypoint) - (uint16_t)((player.object->x >> 16) + player.object->anchor->x));
    dy = (int16_t)(rom16(gs.wind_waypoint + 2) - (uint16_t)((player.object->y >> 16) + player.object->anchor->y));
    if (dx < 0) index += 6;
    if (dy >= 0) index += 3;
    if (dx < 0) dx = (int16_t)-dx;
    if (dy < 0) dy = (int16_t)-dy;
    if (dx < NEAR_WAYPOINT && dy < NEAR_WAYPOINT) o->events |= EV(1, 7);
    if (dy > dx) { if (!((int16_t)((uint16_t)dy >> 1) > dx)) index += 1; }                                  /* steep: straight or diagonal */
    else index += (dy > (int16_t)((uint16_t)dx >> 1)) ? 1 : 2;                                               /* flat */
    rec = ROM_DIRECTIONS + (uint32_t)index * DIRECTION_SIZE;
    gs.wind_offset_x = (int32_t)((uint32_t)rom16(rec) << 16);
    gs.wind_offset_y = (int32_t)((uint32_t)rom16(rec + 2) << 16);
    o->x = (int32_t)((uint32_t)o->x + ((uint32_t)rom16(rec + 0xA) << 16));
    o->y = (int32_t)((uint32_t)o->y + ((uint32_t)rom16(rec + 0xC) << 16));
    gs.wind_attr = rom16(rec + 4);
    o->base_attr = (uint16_t)((o->base_attr & ~(ATTR_HFLIP | ATTR_VFLIP)) | ((gs.wind_attr & ATTR_HFLIP) ^ ATTR_HFLIP));
    gs.wind_direction = (uint8_t)index;
}
static void to_waypoint_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x562B4, 0x557B6 */
    (void)self; (void)link;
    approach(o, screen_x(), screen_y(), 4);
    if (within_32(screen_x(), screen_y(), o->x, o->y)) arrive(o);
}

/* ROM 0x56368 (unreached): drifts to the spot on screen without testing for arrival */
static void drift_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; approach(o, screen_x(), screen_y(), 4); }

static void at_waypoint_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x56302 */
    (void)link; if (o->events & EV(1, 2)) { restart(o); container_enter_template(self, FIGURE_LEAVE, o); }
}
static void at_waypoint_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x5631E */
    static const uint32_t pointing[3] = { LEAF_POINT_A, LEAF_POINT_B, LEAF_POINT_C };                   /* ROM 0x56200: jump table per direction */
    (void)link;
    o->events &= ~(uint32_t)(EV(1, 5) | EV(1, 2));
    o->base_attr = (uint16_t)(((o->base_attr & ~ATTR_VFLIP) | (gs.wind_attr & ATTR_VFLIP)) ^ ATTR_HFLIP);
    leaf(self, gs.wind_direction == 11 ? LEAF_POINT_C : pointing[gs.wind_direction % 3], o);
    sound(SOUND_POINT);
}

/* The waypoint list (0x54972) holds (x, y) word pairs and gates: a negative long is the negated address of a test that must pass before the
 * points behind it are offered. */
/* ROM 0x54938, 0x54940, 0x54948, 0x5494E, 0x54956: the gate tests */
static int gate_open(uint32_t routine) {
    switch (routine) {
    case 0x54938: return (gs.player_flags & 0x20) != 0;
    case 0x54940: return (gs.player_flags & 0x08) != 0;
    case 0x54948: return meeko.first_climb_passed != 0;
    case 0x5494E: return (gs.player_flags & 0x80) != 0;
    case 0x54956: return gs.meeko_actor && (int16_t)((int16_t)(gs.meeko_actor->x >> 16) + gs.meeko_actor->anchor->x) > 0xAB6;
    default: return 0;
    }
}

/* ROM 0x55FAE: every 21 frames: when Pocahontas is near the current waypoint or the one after it, moves the target past it */
static void waypoint_task(FrameTask *task) {
    int16_t px, py, ahead = 0; uint32_t p;
    (void)task;
    if (gs.engine_paused || !player.object) return;
    px = (int16_t)((int16_t)(player.object->x >> 16) + player.object->anchor->x);
    py = (int16_t)((int16_t)(player.object->y >> 16) + player.object->anchor->y);
    if (gs.wind_waypoint_timer) { gs.wind_waypoint_timer--; return; }
    gs.wind_waypoint_timer = WAYPOINT_PERIOD;
    for (p = gs.wind_waypoint_cursor;;) {
        int16_t dx, dy;
        if (rom16(p) == WAYPOINT_END) return;
        if ((int32_t)rom32(p) < 0) {
            if (!gate_open(0u - rom32(p))) return;
            p += 8;
            gs.wind_waypoint_cursor = p;
            while ((int32_t)rom32(p) < 0) p += 4;
            gs.wind_waypoint = p;
            return;
        }
        if (ahead == 2) return;
        dx = (int16_t)(rom16(p) - (uint16_t)px); if (dx < 0) dx = (int16_t)-dx;
        if (dx <= WAYPOINT_REACH) {
            dy = (int16_t)(rom16(p + 2) - (uint16_t)py); if (dy < 0) dy = (int16_t)-dy;
            if (dy <= WAYPOINT_REACH) break;
        }
        p += 4; ahead++;
    }
    if (ahead) gs.wind_waypoint_cursor += 4;
    do p += 4; while ((int32_t)rom32(p) < 0);
    gs.wind_waypoint = p;
}

/* ROM 0x55F82: starts following a waypoint list (not in demo mode) */
void wind_guide_waypoints_start(uint32_t list) {
    uint32_t p = list;
    gs.wind_waypoint_cursor = list;
    while (rom16(p) & 0x8000) p += 4;
    gs.wind_waypoint = p;
    gs.wind_waypoint_timer = 0;
    if (!gs.demo_mode) frame_task_register(sizeof(FrameTask), WAYPOINT_PRIORITY, waypoint_task);
}

void objscripts_register_wind_guide(void) {
    static const struct { uint32_t addr; void (*fn)(Object *, Object **, OwnerState *); } scripts[] = {
        { 0x55402, idle_state }, { 0x55404, wind_init },
        { 0x5557E, arrive_ctrl }, { 0x555D4, arrive_init }, { 0x555F2, arrive_state },
        { 0x5564E, first_loop_ctrl }, { 0x5566A, first_loop_init }, { 0x556AE, first_loop_state },
        { 0x55814, to_target_ctrl }, { 0x55830, to_target_init },
        { 0x55896, rise_ctrl }, { 0x558B2, rise_init }, { 0x558D0, rise_state },
        { 0x5592C, circle_target_ctrl }, { 0x55948, circle_target_init }, { 0x5596C, circle_target_state },
        { 0x559CC, blow_ctrl }, { 0x559E8, blow_init }, { 0x55A1C, idle_state },
        { 0x55A36, blow_back_ctrl }, { 0x55A52, blow_back_init }, { 0x55A70, idle_state },
        { 0x55A8A, blow_end_ctrl }, { 0x55AA6, blow_end_init }, { 0x55ADE, idle_state },
        { 0x55AF8, follow_ctrl }, { 0x55B32, follow_init }, { 0x55B48, follow_state },
        { 0x55BF2, follow_target_ctrl }, { 0x55C2C, follow_target_init }, { 0x55C3E, follow_target_state },
        { 0x55CE2, follow_target_turn_ctrl }, { 0x55CFE, follow_target_turn_init },
        { 0x55D3C, follow_turn_ctrl }, { 0x55D58, follow_turn_init }, { 0x55DB6, follow_state },
        { 0x55E12, leave_ctrl }, { 0x55E22, leave_init }, { 0x55E4C, leave_state },
        { 0x56072, to_waypoint_ctrl }, { 0x560A8, to_waypoint_init }, { 0x562B4, to_waypoint_state },
        { 0x56302, at_waypoint_ctrl }, { 0x5631E, at_waypoint_init }, { 0x56368, drift_state }
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
