/* Slope records: the ground of a level is a set of line segments stored in ROM (ROM 0x77C7A terrain_segment_height_at ...).
 * Record layout (offsets as in the ROM): +0 x, +2 y, +4 width, +6 height (bounding box), +8 collision mask, +0xC previous record (long),
 * +0x10 next record, +0x14 list of link operations, +0x18 x0, +0x1A y0 (start point), +0x1C dx, +0x1E dy (extent), +0x20 gradient (8.8 fixed
 * point, dy per dx). Links and addresses carry a tag in the top byte, see OwnerState.ground_ref. */
#ifndef SLOPE_H
#define SLOPE_H
#include <stdint.h>
#include "game.h"

enum {
    SLOPE_BOX_X = 0, SLOPE_BOX_Y = 2, SLOPE_BOX_W = 4, SLOPE_BOX_H = 6, SLOPE_PREV = 0xC, SLOPE_NEXT = 0x10, SLOPE_OPS = 0x14,
    SLOPE_X0 = 0x18, SLOPE_Y0 = 0x1A, SLOPE_DX = 0x1C, SLOPE_DY = 0x1E, SLOPE_GRADIENT = 0x20,
    SLOPE_TAG_SHIFT = 24, SLOPE_ADDR_MASK = 0xFFFFFF
};

static inline int16_t  slope_i16(uint32_t s, unsigned off) { return (int16_t)rom16((s & SLOPE_ADDR_MASK) + off); }
static inline uint32_t slope_link(uint32_t s, unsigned off) { return rom32((s & SLOPE_ADDR_MASK) + off); }   /* keeps the tag byte */

/* ROM 0x77C7A: height of the line above a point `rel_x` pixels right of the start point (low word of the result is the pixel offset). */
static inline int32_t slope_height_at(uint32_t s, int16_t rel_x) { return ((int32_t)rel_x * slope_i16(s, SLOPE_GRADIENT)) >> 8; }

/* ROM 0x77C84: where a point (relative to the start) lies against the extent: 0 inside, 1 beyond the end, -1 before the start. */
static inline int slope_side_test(uint32_t s, int16_t rel_x) {
    int16_t dx = slope_i16(s, SLOPE_DX);
    if (dx >= 0) return rel_x < 0 ? -1 : (rel_x > dx ? 1 : 0);
    return rel_x > 0 ? 1 : (rel_x < dx ? -1 : 0);
}
#endif
