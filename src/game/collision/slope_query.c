#include "collision/slope_query.h"
#include "collision/slope.h"
#include "collision/terrain_segment.h"

enum { TREE_LEAF = 0x8000, SCORE_UNSET = 0xFFFF, SCORE_BIAS = 0x4000, GRAB_TAG = 0xFF000000u };

/* empties the best hit before a query */
void slope_best_init(SlopeBest *best) { best->seg = 0; best->score = SCORE_UNSET; best->aux = SCORE_UNSET; }

/* The ROM ranks candidates by this value (lower wins): the height of the line at an x offset equal to the box's vertical movement (sic,
 * ROM 0x77BB2 uses d3 where the x offset would be expected) relative to the actor, biased to stay positive. */
static uint16_t slope_score(uint32_t seg, int16_t y, int16_t dy) {
    return (uint16_t)((slope_height_at(seg, dy) + slope_i16(seg, SLOPE_Y0) - y + SCORE_BIAS) & 0xFFFF);
}

/* ROM 0x77BB2 */
static void slope_candidate(SlopeBest *best, uint32_t seg, uint16_t aux, int16_t y, int16_t dy) {
    if (!seg || seg == best->seg) return;
    if (best->seg) {
        uint16_t score;
        if ((int16_t)best->score < 0) best->score = slope_score(best->seg, y, dy);
        score = slope_score(seg, y, dy);
        if (score >= best->score) return;
        best->score = score;
    }
    best->seg = seg; best->aux = aux;
}

/* ROM 0x77A7E object_list_box_query: slopes whose bounding box touches the movement box and which the movement crosses from above */
void collision_slope_list_query(SlopeBest *best, uint32_t list, int16_t x, int16_t y, int16_t dx, int16_t dy) {
    int16_t bx = x, by = y, bw = dx, bh = dy;
    if (bw < 0) { bx = (int16_t)(bx + bw); bw = (int16_t)-bw; }
    if (bh < 0) { by = (int16_t)(by + bh); bh = (int16_t)-bh; }
    for (list &= SLOPE_ADDR_MASK;; list += 4) {
        uint32_t seg = rom32(list) & SLOPE_ADDR_MASK;
        int16_t d5, line;
        if (!seg) return;
        d5 = (int16_t)(slope_i16(seg, SLOPE_BOX_X) - bx);
        if (d5 > bw || d5 < -slope_i16(seg, SLOPE_BOX_W)) continue;
        d5 = (int16_t)(slope_i16(seg, SLOPE_BOX_Y) - by);
        if (d5 > bh || d5 < -slope_i16(seg, SLOPE_BOX_H)) continue;
        line = (int16_t)(((((int32_t)(int16_t)(x - slope_i16(seg, SLOPE_X0)) * slope_i16(seg, SLOPE_GRADIENT)) + 0x80) >> 8) + slope_i16(seg, SLOPE_Y0) - y);
        if (line < 0) continue;                                   /* the line passes above the actor */
        line = (int16_t)(((((int32_t)(int16_t)(x + dx - slope_i16(seg, SLOPE_X0)) * slope_i16(seg, SLOPE_GRADIENT)) >> 8)) + slope_i16(seg, SLOPE_Y0) - dy - y);
        if (line > 1) continue;                                   /* ... and the end of the movement is still above it */
        if ((int16_t)(x - slope_i16(seg, SLOPE_X0)) < 0) continue;/* left of the start point */
        slope_candidate(best, seg, (uint16_t)(x - slope_i16(seg, SLOPE_X0)), y, dy);
    }
}

/* ROM 0x77A04 level_collision_query. A node is a word key followed by an offset word: key >= 0 splits on y at key, a negative key splits on
 * x at -key; the lower half follows the offset word inline, the upper half lies `offset` bytes after the offset word. 0x8000 = leaf. */
void collision_slope_tree_query(SlopeBest *best, uint32_t node, int16_t x, int16_t y, int16_t dx, int16_t dy) {
    int16_t x0 = x, y0 = y, x1, y1;                               /* the box as min/max corners */
    if (dx < 0) x0 = (int16_t)(x0 + dx);
    if (dy < 0) y0 = (int16_t)(y0 + dy);
    x1 = (int16_t)(x0 + (dx < 0 ? -dx : dx)); y1 = (int16_t)(y0 + (dy < 0 ? -dy : dy));
    for (node &= SLOPE_ADDR_MASK;;) {
        int16_t key = (int16_t)rom16(node), lo, hi, off;
        node += 2;
        if ((uint16_t)key == TREE_LEAF) { collision_slope_list_query(best, node, x, y, dx, dy); return; }
        off = (int16_t)rom16(node);
        if (key >= 0) { lo = y0; hi = y1; } else { key = (int16_t)-key; lo = x0; hi = x1; }
        if (lo > key) { node += off; continue; }                  /* only the upper half */
        if (hi <= key) { node += 2; continue; }                   /* only the lower half */
        collision_slope_tree_query(best, node + off, x, y, dx, dy);
        node += 2;
    }
}

/* Slope records of a moving surface are relative to the surface's reference frame; the movement box is shifted accordingly. */
/* tests the slopes of one moving surface in its own coordinates */
static void query_surface_slopes(SlopeBest *best, SurfaceHit *hit, Surface *s, int16_t x, int16_t y, int16_t dx, int16_t dy) {
    const TerrainSegment *seg = s->segment;
    int16_t rx = (int16_t)(x - seg->x), ry = (int16_t)(y - seg->y - s->dy), rdy = (int16_t)(dy + s->dy);
    int16_t bx = rx, by = ry, bw = dx, bh = rdy, d5;
    uint32_t before = best->seg;
    if (bw < 0) { bx = (int16_t)(bx + bw); bw = (int16_t)-bw; }
    if (bh < 0) { by = (int16_t)(by + bh); bh = (int16_t)-bh; }
    d5 = (int16_t)(s->ext_x_pos - bx);
    if (d5 > bw || d5 < -s->ext_x_neg) return;
    d5 = (int16_t)(s->ext_y_pos - by);
    if (d5 > bh || d5 < -s->ext_y_neg) return;
    if (!s->shape) return;
    collision_slope_list_query(best, s->shape, rx, ry, dx, rdy);
    if (best->seg != before) { hit->kind = SURFACE_HIT_SLOPE; hit->surface = s; }
}

/* ROM 0x7654E surface_query. List A: surfaces with slopes; list B: grab points (a box the actor's box must contain the point of). */
void collision_surface_query(SlopeBest *best, SurfaceHit *hit, int16_t x, int16_t y, int16_t dx, int16_t dy, uint16_t groups) {
    Surface *s;
    hit->kind = SURFACE_HIT_NONE; hit->surface = 0;
    for (s = surface_first(SURFACE_LIST_A); s; s = (Surface *)s->node.next)
        if (s->mask & groups) query_surface_slopes(best, hit, s, x, y, dx, dy);
    for (s = surface_first(SURFACE_LIST_B); s; s = (Surface *)s->node.next) {
        const TerrainSegment *seg;
        int16_t rx, ry, rbottom;
        if (!(s->mask & groups)) continue;
        seg = s->segment;
        rx = (int16_t)(x - seg->x); ry = (int16_t)(y - seg->y - s->dy);
        rbottom = (int16_t)(dy + s->dy);
        if (ry >= s->ext_y_pos) continue;
        rbottom = (int16_t)(rbottom + ry);
        if (rbottom < s->ext_y_pos) continue;
        rx = (int16_t)(rx - s->ext_x_neg);
        if (rx >= s->ext_x_pos) continue;
        rx = (int16_t)(rx + 2 * s->ext_x_neg);
        if (rx < s->ext_x_pos) continue;
        hit->kind = SURFACE_HIT_GRAB; hit->surface = s;
        best->seg |= GRAB_TAG;
    }
}
