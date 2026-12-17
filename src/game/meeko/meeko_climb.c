/* Meeko's search for something to climb or jump from (ROM 0x42A44, 0x42B3E, 0x42BA0): compares his position and movement with the level's
 * lists of trunks (meeko.climb_list) and walls (meeko.wall_list) and raises event bits for the states to react to. */
#include "meeko/meeko.h"
#include "collision/slope_query.h"
#include "level/trigger_lines.h"
#include "object/owner_motion.h"
#include "player/player.h"
#include "game.h"

enum {
    ENTRY_BYTES = 14, LIST_END = 0x8000,
    E_X = 0, E_Y = 2, E_HEIGHT = 4, E_SIDE = 0xA,
    EV_CLIMB_FOUND = OWNER_EVENT_BYTE_BIT(0, 0), EV_WALL_FOUND = OWNER_EVENT_BYTE_BIT(0, 1), EV_BIT_0_2 = OWNER_EVENT_BYTE_BIT(0, 2),
    EV_ON_GROUND = 0x8000, ATTR_HFLIP = 0x800, STATE_JUMPING = 0x0E,
    GRAB_LEFT = 22, GRAB_RIGHT = 10, GROUND_PROBE_DEPTH = 0x24
};

/* signed ROM word */
static int16_t s16at(uint32_t a) { return (int16_t)rom16(a); }

/* ROM 0x42B3E: a wall of wall_list crossed by this frame's horizontal movement (in the direction the entry is tagged with) at Meeko's height */
static uint32_t wall_crossed(const OwnerState *o) {
    uint32_t e = meeko.wall_list;
    int16_t x1 = gs.actor_origin_x, x2 = (int16_t)(x1 + (int16_t)(o->vel_x >> 16)), t, y = (int16_t)(o->y >> 16);
    unsigned dir = 0;
    if (!e || x1 == x2) return 0;
    if (o->vel_x < 0) { t = x1; x1 = x2; x2 = t; dir = 1; }
    for (; s16at(e) >= 0; e += ENTRY_BYTES) {
        if (rom8(e + E_SIDE) != dir) continue;
        if (x1 > s16at(e + E_X) || x2 < s16at(e + E_X)) continue;
        if (s16at(e + E_Y) < y || (int16_t)(s16at(e + E_Y) - s16at(e + E_HEIGHT)) > y) continue;
        return e;
    }
    return 0;
}

void meeko_find_climbables(OwnerState *o) {                                 /* ROM 0x42A44 */
    uint32_t e = meeko.climb_list;
    int16_t x_now = gs.actor_origin_x, x_prev = (int16_t)meeko.previous_x, lo = x_now, hi = x_prev, t, y = (int16_t)(o->y >> 16);
    int on_ground = (o->events & EV_ON_GROUND) != 0, facing_left = (o->base_attr & ATTR_HFLIP) != 0;
    uint32_t wall;
    o->events &= 0xFCFFFFFFu;
    meeko.previous_x = (uint16_t)x_now;
    if (o->vel_x < 0) { t = lo; lo = hi; hi = t; }                           /* lo = previous x when moving left (the original keeps d0/d1 in that order) */
    for (; e && s16at(e) >= 0; e += ENTRY_BYTES) {
        int16_t ex = s16at(e + E_X), top;
        if (!on_ground) { if (x_prev == ex || hi > ex || lo < ex) continue; }
        else if (!facing_left) { if ((int16_t)(ex + GRAB_RIGHT) <= lo || (int16_t)(ex - GRAB_LEFT) > lo) continue; }
        else { if ((int16_t)(ex - GRAB_RIGHT) > lo || (int16_t)(ex + GRAB_LEFT) < lo) continue; }
        if (s16at(e + E_Y) < y) break;                                         /* the original leaves the loop here */
        top = (int16_t)(s16at(e + E_Y) - s16at(e + E_HEIGHT));
        if (top > y) break;
        if (o->state_id == STATE_JUMPING) {
            SlopeBest best; slope_best_init(&best);
            collision_slope_tree_query(&best, gs.level_data_a, (int16_t)(o->x >> 16), y, 0, GROUND_PROBE_DEPTH);
            if (best.seg) break;
        }
        o->events |= EV_CLIMB_FOUND; meeko.found_climb = e;
        break;
    }
    wall = wall_crossed(o);
    if (wall) { o->events |= EV_WALL_FOUND; meeko.found_wall = wall; }
}

/* code the original repeats inline in these state scripts: faces the direction he moves */
void meeko_face_velocity(OwnerState *o) {
    if (!o->vel_x) return;
    o->base_attr &= (uint16_t)~ATTR_HFLIP;
    if (o->vel_x < 0) o->base_attr |= ATTR_HFLIP;
}

/* code the original repeats inline in these state scripts: pad driven horizontal speed */
void meeko_pad_approach(OwnerState *o, int32_t step, int32_t speed) {
    int32_t target = (o->events & OWNER_INPUT_FORWARD) ? speed : (o->events & OWNER_INPUT_BACK) ? -speed : 0;
    owner_approach(o, &o->vel_x, target, step, 1);
}

/* after the climbables search: puts Meeko on the found climb entry */
void meeko_snap_to_climb(OwnerState *o) {
    int16_t x, y;
    if (!(o->events & EV_CLIMB_FOUND)) return;
    o->x = (int32_t)((uint32_t)(uint16_t)s16at(meeko.found_climb + E_X) << 16);        /* the fraction is cleared */
    x = (int16_t)((o->x >> 16) + o->anchor->x); y = (int16_t)((o->y >> 16) + o->anchor->y);
    gs.actor_origin_x = x; gs.actor_origin_y = y;
    o->vel_x = 0; o->vel_y = 0;
}

/* ROM 0x58DC2 */
void meeko_floor_line(OwnerState *o) { meeko.trigger_line = player_trigger_line_find(o, 0x1C, 0); }

/* ROM 0x4E570 + 0x5AC44: is Meeko inside one of the regions of the level's region list? */
void meeko_acquire_target(OwnerState *o) {
    int16_t x = (int16_t)(o->x >> 16), y = (int16_t)(o->y >> 16);
    uint32_t r = gs.death_zone_list;                 /* the death rectangles double as Meeko's rescue regions */
    meeko.target_found = 0;
    for (; r && (int16_t)rom16(r) != (int16_t)LIST_END; r += 0x10) {
        if (x < s16at(r)) break;                                  /* sorted by x1 */
        if (x >= s16at(r + 4) || y < s16at(r + 2) || y >= s16at(r + 6)) continue;
        meeko.target_found = 0xFF; meeko.target = r;
        break;
    }
    if (meeko.target_found) o->events |= OWNER_EVENT_BYTE_BIT(1, 3);
}

/* ROM 0x5B218: position += velocity, origin follows */
void meeko_step(OwnerState *o) {
    o->x += o->vel_x; o->y += o->vel_y;
    gs.actor_origin_x = (int16_t)(o->x >> 16); gs.actor_origin_y = (int16_t)(o->y >> 16);
}

/* ROM 0x42BA0: raises event bit 0.2 while Meeko's height is inside one of the two ranges of the climb entry he found */
void meeko_climb_range_check(OwnerState *o) {
    uint32_t e = meeko.found_climb; int16_t y = (int16_t)(o->y >> 16);
    o->events &= 0xFBFFFFFFu;
    if (s16at(e + 6) <= y && s16at(e + 8) >= y) o->events |= EV_BIT_0_2;
    if (s16at(e + 0xA) > y) return;
    if (s16at(e + 0xC) < y) return;
    o->events |= EV_BIT_0_2;
}
