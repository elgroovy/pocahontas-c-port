/* Movement helpers shared by several player states. */
#include "player/player.h"
#include "collision/slope.h"
#include "game.h"

/* ROM 0x374E6: when standing on a level slope, a jump/hop adds |slope rise / run| * speed to the vertical velocity: the sign follows the slope direction
 * and the facing, so the hop is stronger or weaker depending on the way the slope tilts. `speed` is the d1 argument. */
void player_add_slope_vertical_velocity(OwnerState *o, int16_t speed) {
    uint32_t s = o->ground_ref;
    int16_t dx, dy; int32_t d;
    if ((int8_t)(s >> SLOPE_TAG_SHIFT) >= 2 || !s) return;
    dy = slope_i16(s, SLOPE_DY); dx = slope_i16(s, SLOPE_DX);
    if (!dx) return;
    d = (int32_t)(dy < 0 ? -dy : dy) * speed;
    d = (int32_t)(int16_t)(d / dx) * 256;
    if ((dy < 0) == ((o->base_attr & 0x800) != 0)) o->vel_y += d; else o->vel_y -= d;
}

/* ROM 0x77CA8 terrain_segment_chain_extents: how far the standing surface goes on, in pixels, ahead of the actor (in its facing direction) and
 * behind it, following the chain of linked slope records (+0xC previous, +0x10 next). 0/0 when not standing on a level slope. */
void player_chain_extents(const OwnerState *o, int16_t *ahead, int16_t *behind) {
    uint32_t s = o->ground_ref, p;
    int16_t x = (int16_t)(o->x >> 16), left, right;
    if (((int8_t)(s >> SLOPE_TAG_SHIFT) == 2) || !s) { *ahead = *behind = 0; return; }
    left = (int16_t)(x - slope_i16(s, SLOPE_X0));
    for (p = slope_link(s, SLOPE_PREV); p & SLOPE_ADDR_MASK; p = slope_link(p, SLOPE_PREV)) left = (int16_t)(left + slope_i16(p, SLOPE_DX));
    right = (int16_t)(slope_i16(s, SLOPE_X0) + slope_i16(s, SLOPE_DX) - x);
    for (p = slope_link(s, SLOPE_NEXT); p & SLOPE_ADDR_MASK; p = slope_link(p, SLOPE_NEXT)) right = (int16_t)(right + slope_i16(p, SLOPE_DX));
    if (o->base_attr & 0x800) { *ahead = left; *behind = right; } else { *ahead = right; *behind = left; }
}

/* ROM 0x422D8: raises event bit `event` while the actor's position lies inside one of the boxes {x1, y1, x2, y2} of the level's zone list (player.event_zone_list,
 * sorted by x1, 0x8000 ends); clears it otherwise. */
void player_event_zone_update(OwnerState *o, unsigned event) {
    uint32_t z = player.event_zone_list;
    int16_t x = (int16_t)(o->x >> 16), y = (int16_t)(o->y >> 16);
    o->events &= ~(1u << event);
    if (!z) return;
    for (z &= 0xFFFFFF; rom16(z) != 0x8000; z += 8) {
        if (x < (int16_t)rom16(z)) return;
        if (x >= (int16_t)rom16(z + 4)) continue;
        if (y < (int16_t)rom16(z + 2) || y >= (int16_t)rom16(z + 6)) continue;
        o->events |= 1u << event; return;
    }
}

/* ROM 0x4305C / 0x430BC: does a wall column entry {x, ytop, ybot} cross the strip the player's body sweeps over `y_low..y_high` (screen y grows
 * downwards) between start x and target x? Right-movers use the table at level_data_b + 4, left-movers the one at +0. */
static int wall_list_hit(uint32_t list, int right, int16_t x0, int16_t target, int16_t y_high, int16_t y_low) {
    for (list &= 0xFFFFFF; (int16_t)rom16(list) >= 0; list += 6) {
        int16_t x = (int16_t)rom16(list), top = (int16_t)rom16(list + 2), bottom = (int16_t)rom16(list + 4);
        if (y_high <= top) continue;
        if (right ? (x0 >= x || target <= x) : (x0 <= x || target >= x)) continue;
        if (y_low >= bottom) continue;
        return 1;
    }
    return 0;
}

/* ROM 0x42FF6 player_state_042FF6: is there a wall within `dist` pixels ahead of the player (facing direction) at body height (16..32 px above the feet)? */
int player_wall_ahead(const OwnerState *o, int16_t dist) {
    int flip = (o->base_attr & 0x800) != 0;
    int16_t x0 = (int16_t)((o->x >> 16) + o->anchor->x), y = (int16_t)((o->y >> 16) + o->anchor->y);
    int16_t y_high = (int16_t)(y - 0x10), y_low = (int16_t)(y - 0x20), target, col_start = (int16_t)(x0 & 0xFF00), col_end;
    uint32_t table = (gs.level_data_b & 0xFFFFFF) + (flip ? 0 : 4), columns = rom32(table) & 0xFFFFFF, list;
    target = flip ? (int16_t)(x0 - dist) : (int16_t)(x0 + dist);
    col_end = (int16_t)(target & 0xFF00);
    if (col_end && (list = rom32(columns + ((uint16_t)col_end >> 6))) && wall_list_hit(list, !flip, x0, target, y_high, y_low)) return 1;
    if ((list = rom32(columns + ((uint16_t)col_start >> 6))) && wall_list_hit(list, !flip, x0, target, y_high, y_low)) return 1;
    return 0;
}
