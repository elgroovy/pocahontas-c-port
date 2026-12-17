#include "collision/ground.h"
#include "collision/box_query.h"
#include "collision/slope.h"
#include "collision/slope_query.h"
#include "collision/terrain_segment.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

enum { GROUND_TAG_SURFACE_SLOPE = 1, GROUND_TAG_GRAB = 2, GROUND_ATTACH_DEPTH = 0x32 };
enum { OP_JUMP = 0, OP_SNAP = 4, OP_CONDITIONAL = 8, OP_BYTES = 0xC, OP_END = 0x8000, OP_ENDMARK_ROM = 0x76FCE };

/* tag byte of the ground reference */
static unsigned ground_tag(const OwnerState *a) { return a->ground_ref >> SLOPE_TAG_SHIFT; }
/* the actor's landing event bit (+0x21) */
static uint32_t event_bit(const OwnerState *a) { return 1u << (a->land_event & 31); }   /* bset on a data register: bit number modulo 32 */

/* ROM 0x752EA terrain_segment_transfer: re-expresses the actor's position relative to another reference frame. The camera anchor
 * is not a counted segment (its flag byte is set). */
static int anchor_counted(const Point16 *p) { return p != &gs.camera_anchor && ((const TerrainSegment *)p)->flag == 0; }
static void actor_transfer(OwnerState *a, const Point16 *from, const Point16 *to) {
    int16_t dx = (int16_t)(to->x - from->x), dy = (int16_t)(to->y - from->y);
    a->x -= (int32_t)((uint32_t)(uint16_t)dx << 16);
    a->y -= (int32_t)((uint32_t)(uint16_t)dy << 16);
    a->anchor = to;
    if (anchor_counted(from)) ((TerrainSegment *)from)->users--;
    if (anchor_counted(to)) ((TerrainSegment *)to)->users++;
}

/* ROM 0x79094 object_detach_segment */
void collision_actor_detach(OwnerState *a) {
    a->ground_ref = 0; a->ground_surface = 0;
    a->events &= ~event_bit(a);
    actor_transfer(a, a->anchor, &gs.camera_anchor);
}

/* pixel word of the actor's x */
static int16_t pos_x(const OwnerState *a) { return (int16_t)(a->x >> 16); }
/* pixel word of the actor's y */
static int16_t pos_y(const OwnerState *a) { return (int16_t)(a->y >> 16); }
/* writes the pixel word of x */
static void set_pos_x(OwnerState *a, int16_t v) { a->x = (int32_t)((uint32_t)(a->x & 0xFFFF) | ((uint32_t)(uint16_t)v << 16)); }
/* writes the pixel word of y */
static void set_pos_y(OwnerState *a, int16_t v) { a->y = (int32_t)((uint32_t)(a->y & 0xFFFF) | ((uint32_t)(uint16_t)v << 16)); }

/* ---- walking along the slope chain ---- */

typedef struct Walk { uint32_t seg; int16_t x_new, x_old; int result; } Walk;   /* result: 0 on the chain, 1 off its end, -1 off its start/blocked */

/* C only: diagnostic: reports a slope callback not ported yet */
static void note_unported_callback(uint32_t fn) {
    static uint32_t last;
    if (fn != last) { last = fn; fprintf(stderr, "slope link callback 0x%06X is not ported (assumed true)\n", (unsigned)fn); }
}

/* Link operations of a slope record (ROM 0x76E78..0x7701C): when the walked range passes the operation's x, it continues in another
 * record (JUMP, CONDITIONAL) or snaps the position to x (SNAP). */
static void run_link_ops(Walk *w, uint32_t *seg_io) {
    uint32_t seg = *seg_io, ops = slope_link(seg, SLOPE_OPS) & SLOPE_ADDR_MASK, a4;
    int16_t d0 = w->x_new, d1 = w->x_old;
    if (!ops) return;
    for (a4 = ops; (uint16_t)rom16(a4) != OP_END; a4 += OP_BYTES) {
        int16_t x = (int16_t)rom16(a4);
        int fires = d0 >= x ? !(d1 > x) : !(d1 < x);
        uint32_t prev = seg;
        if (!fires) continue;
        switch (rom16(a4 + 2)) {
        case OP_JUMP: {                                           /* ROM 0x76FB8: continue with the operations of another record */
            uint32_t next = rom32(a4 + 4) & SLOPE_ADDR_MASK, l;
            seg = next;
            l = slope_link(next, SLOPE_OPS) & SLOPE_ADDR_MASK;
            a4 = (l ? l + 4 : OP_ENDMARK_ROM) - OP_BYTES;
            break; }
        case OP_SNAP:                                             /* ROM 0x76FD0 */
            d0 = x; break;
        case OP_CONDITIONAL: {                                    /* ROM 0x76FD6: callback decides whether to continue in another record */
            uint32_t fn = rom32(a4 + 4) & SLOPE_ADDR_MASK, l, other;
            if (fn) note_unported_callback(fn);
            other = rom32(a4 + 8) & SLOPE_ADDR_MASK;
            l = slope_link(other, SLOPE_OPS) & SLOPE_ADDR_MASK;
            seg = other;
            a4 = (l ? l - OP_BYTES : 0x76FC2) - OP_BYTES;
            d0 = (int16_t)(d0 + slope_i16(prev, SLOPE_X0) - slope_i16(seg, SLOPE_X0));
            d1 = (int16_t)(d1 + slope_i16(prev, SLOPE_X0) - slope_i16(seg, SLOPE_X0));
            break; }
        default: break;
        }
    }
    *seg_io = seg; w->x_new = d0; w->x_old = d1;
}

/* half of the height change */
static int16_t half_rise(int16_t dy) { return (int16_t)((uint16_t)dy >> 1); }
/* the neighbouring record of the chain */
static uint32_t slope_neighbour(uint32_t seg, unsigned off) {
    uint32_t link = slope_link(seg, off);
    if (link >> SLOPE_TAG_SHIFT) { fprintf(stderr, "slope chain: tagged link 0x%08X is not ported\n", (unsigned)link); return 0; }
    return link;
}

/* ROM 0x76EB8: the position lies before the start of `cur`; continue on the previous record unless it is too steep */
static int walk_to_previous(Walk *w, uint32_t cur, int16_t *x_new, int16_t *x_old) {
    uint32_t prev = slope_neighbour(cur, SLOPE_PREV);
    int16_t rise, len;
    w->seg = cur;
    if (!prev) { w->x_old = 0; w->result = -1; return 1; }
    w->seg = prev; rise = slope_i16(prev, SLOPE_DY); len = slope_i16(prev, SLOPE_DX);
    if (rise < 0) {
        rise = half_rise((int16_t)-rise);
        if (rise >= len) { w->x_old = 0; w->result = -1; return 1; }
    }
    if (half_rise(rise) >= len) {                                 /* ROM 0x76F7E: too steep, stay at the start of this record */
        uint32_t back = slope_link(prev, SLOPE_NEXT) & SLOPE_ADDR_MASK;
        w->x_new = 0;
        if (!back) { w->x_old = 0; w->result = -1; return 1; }
        w->seg = back; w->result = 0; return 1;
    }
    *x_new = (int16_t)(*x_new + slope_i16(cur, SLOPE_X0) - slope_i16(prev, SLOPE_X0));
    *x_old = (int16_t)(*x_old + slope_i16(cur, SLOPE_X0) - slope_i16(prev, SLOPE_X0));
    return 0;
}

/* ROM 0x76F28: the position lies beyond the end of `cur` */
static int walk_to_next(Walk *w, uint32_t cur, int16_t *x_new, int16_t *x_old) {
    uint32_t next = slope_neighbour(cur, SLOPE_NEXT);
    int16_t rise, len;
    w->seg = cur; w->x_old = slope_i16(cur, SLOPE_DY); w->result = 1;
    if (!next) return 1;
    w->seg = next; rise = slope_i16(next, SLOPE_DY); len = slope_i16(next, SLOPE_DX);
    if (rise >= 0) {
        if (half_rise(rise) >= len) return 1;
    } else {
        rise = half_rise((int16_t)-rise);
        if (rise >= len) {                                        /* ROM 0x76F8C: steep descent, stay at the end of the previous record */
            uint32_t back = slope_link(next, SLOPE_PREV) & SLOPE_ADDR_MASK;
            if (!back) return 1;
            w->seg = back; w->x_new = slope_i16(back, SLOPE_DX); w->result = 0; return 1;
        }
    }
    *x_new = (int16_t)(*x_new + slope_i16(cur, SLOPE_X0) - slope_i16(next, SLOPE_X0));
    *x_old = (int16_t)(*x_old + slope_i16(cur, SLOPE_X0) - slope_i16(next, SLOPE_X0));
    return 0;
}

/* ROM 0x76E78 terrain_segment_walk: x_new/x_old are relative to the start of `seg`. Crossing the end of a record continues on the next one. */
static Walk slope_walk(uint32_t seg, int16_t x_new, int16_t x_old) {
    Walk w;
    for (;;) {
        int side;
        w.x_new = x_new; w.x_old = x_old; w.seg = seg;
        run_link_ops(&w, &seg);
        x_new = w.x_new; x_old = w.x_old; w.seg = seg;
        side = slope_side_test(seg, x_new);
        if (side == 0) { w.result = 0; return w; }
        w.x_new = x_new; w.x_old = x_old;
        if (side < 0 ? walk_to_previous(&w, seg, &x_new, &x_old) : walk_to_next(&w, seg, &x_new, &x_old)) return w;
        seg = w.seg;
    }
}

/* ---- standing on the ground ---- */

typedef struct GroundStep { uint32_t seg; int result; } GroundStep;

/* ROM 0x76DE0 object_ground_step: moves a standing actor by its horizontal velocity along the slope chain. result != 0 = it left the chain. */
static GroundStep ground_step(OwnerState *a, uint32_t seg) {
    GroundStep g; int16_t x = pos_x(a), nx, dx; uint32_t sum;
    g.seg = seg; g.result = 0;
    sum = (uint32_t)a->x + (uint32_t)a->vel_x;
    dx = (int16_t)((sum >> 16) - (uint16_t)x);
    if (dx == 0 && ground_tag(a) == 0) { a->x += a->vel_x; return g; }
    {
        int16_t ax = a->anchor->x, ay = a->anchor->y, ddy = 0;
        collision_level_box_query(a, (int16_t)(x + ax), (int16_t)(pos_y(a) + ay), &dx, &ddy, a->group_bit);
    }
    nx = (int16_t)(dx + x);
    {
        int16_t x0 = slope_i16(seg, SLOPE_X0);
        Walk w = slope_walk(seg, (int16_t)(nx - x0), (int16_t)(x - x0));
        int16_t rel, y;
        g.seg = w.seg; g.result = w.result;
        set_pos_x(a, (int16_t)(w.x_new + slope_i16(w.seg, SLOPE_X0)));
        rel = (int16_t)(pos_x(a) - slope_i16(w.seg, SLOPE_X0));
        y = w.result == 0 ? (int16_t)slope_height_at(w.seg, rel) : w.x_old;
        a->y = (int32_t)((uint32_t)(uint16_t)(int16_t)(y + slope_i16(w.seg, SLOPE_Y0)) << 16);
    }
    return g;
}

/* Probe result of an airborne movement (ROM 0x7743C object_probe_move) */
typedef struct Probe { int16_t x, y, dx, dy; uint32_t frac_x, frac_y; SlopeBest best; SurfaceHit hit; } Probe;

/* ROM 0x7743C: airborne movement probe: walls, then slopes and moving surfaces along the velocity */
static void probe_move(OwnerState *a, Probe *p) {
    int16_t x = gs.actor_origin_x, y = gs.actor_origin_y;
    uint32_t sx = ((uint32_t)(uint16_t)x << 16) | (a->x & 0xFFFF), sy = ((uint32_t)(uint16_t)y << 16) | (a->y & 0xFFFF);
    uint32_t ex = sx + (uint32_t)a->vel_x, ey = sy + (uint32_t)a->vel_y;
    int16_t dx = (int16_t)((ex >> 16) - (uint16_t)x), dy = (int16_t)((ey >> 16) - (uint16_t)y);
    p->frac_x = ex & 0xFFFF; p->frac_y = ey & 0xFFFF;
    collision_level_box_query(a, x, y, &dx, &dy, a->group_bit);
    slope_best_init(&p->best);
    collision_slope_tree_query(&p->best, gs.level_data_a, x, y, dx, dy);
    collision_surface_query(&p->best, &p->hit, x, y, dx, dy, a->group_bit);
    p->x = x; p->y = y; p->dx = dx; p->dy = dy;
}

/* ROM 0x7904E: stand on the slope: the position follows from the x offset the probe found plus the horizontal velocity */
static void stand_on_slope(OwnerState *a, uint32_t ref, uint16_t aux) {
    uint32_t seg = ref & SLOPE_ADDR_MASK;
    int16_t rel = (int16_t)(aux + (int16_t)(a->vel_x >> 16)), x, y;
    a->ground_ref = ref;
    x = (int16_t)(rel + slope_i16(seg, SLOPE_X0));
    y = (int16_t)(slope_height_at(seg, rel) + slope_i16(seg, SLOPE_Y0));
    a->x = (int32_t)((uint32_t)(uint16_t)x << 16); a->y = (int32_t)((uint32_t)(uint16_t)y << 16);
    a->events |= event_bit(a);
}

/* ROM 0x78FB6 object_attach_segment: the movement ended on a slope or a grab point */
static void attach(OwnerState *a, const Probe *p) {
    const Surface *s = p->hit.surface;
    if (p->hit.kind == SURFACE_HIT_GRAB) {
        const TerrainSegment *seg = s->segment;
        a->ground_ref = (uint32_t)GROUND_TAG_GRAB << SLOPE_TAG_SHIFT; a->ground_surface = p->hit.surface;
        set_pos_x(a, s->ext_x_pos); set_pos_y(a, s->ext_y_pos);
        a->vel_x = 0; a->vel_y = 0; a->grab_reset_byte = 0;
        surface_callback_run((Surface *)s, a);
        set_pos_x(a, (int16_t)(pos_x(a) + seg->x)); set_pos_y(a, (int16_t)(pos_y(a) + seg->y));
        actor_transfer(a, a->anchor, (const Point16 *)seg);
        a->events |= event_bit(a);
        return;
    }
    if (p->hit.kind == SURFACE_HIT_SLOPE) {
        surface_callback_run((Surface *)s, a);
        actor_transfer(a, a->anchor, (const Point16 *)s->segment);
        stand_on_slope(a, (p->best.seg & SLOPE_ADDR_MASK) | ((uint32_t)GROUND_TAG_SURFACE_SLOPE << SLOPE_TAG_SHIFT), p->best.aux);
        return;
    }
    stand_on_slope(a, p->best.seg, p->best.aux);
}

/* ROM 0x5A34C/0x78FB6 use: looks for ground at (x, y) within `depth` pixels below and stands the actor on it; returns the slope record (0 = none) */
uint32_t collision_actor_land_at(OwnerState *a, int16_t x, int16_t y, int16_t depth) {
    SlopeBest best; slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, y, 0, depth);
    if (!best.seg) return 0;
    stand_on_slope(a, best.seg, best.aux);
    return best.seg;
}

/* ROM 0x78FB6 for a known slope record: stands the actor on it at x = record origin + rel_x */
void collision_actor_stand_on_slope(OwnerState *a, uint32_t slope_record, int16_t rel_x) { stand_on_slope(a, slope_record, (uint16_t)rel_x); }

/* ROM query at (x, y) reaching (dx, depth), then 0x78FB6: stands the actor on the slope found, at its own x; returns 0 when there is none */
int collision_actor_attach_ground(OwnerState *a, int16_t x, int16_t y, int16_t dx, int16_t depth) {
    SlopeBest best; slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, y, dx, depth);
    if (!best.seg) return 0;
    stand_on_slope(a, best.seg, (uint16_t)(x - slope_i16(best.seg & SLOPE_ADDR_MASK, SLOPE_X0)));
    return 1;
}

/* ROM 0x77A04 / 0x7654E / 0x78FB6: queries slopes and surfaces below a point and stands the actor on the hit */
int collision_actor_attach_surface(OwnerState *a, int16_t x, int16_t y, int16_t depth) {
    Probe p; slope_best_init(&p.best);
    collision_slope_tree_query(&p.best, gs.level_data_a, x, y, 0, depth);
    collision_surface_query(&p.best, &p.hit, x, y, 0, depth, a->group_bit);
    if (!p.best.seg && p.hit.kind == SURFACE_HIT_NONE) return 0;
    attach(a, &p);
    return 1;
}

/* ground below the point (x, y): the slope record found within `depth` pixels (0 = none), nothing is changed */
/* ROM 0x77A04: slope record found below a point, the actor is not changed */
uint32_t collision_ground_below(int16_t x, int16_t y, int16_t depth) {
    SlopeBest best; slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, y, 0, depth);
    return best.seg;
}

/* ROM 0x5DE30 (the spawn-time ground attach of the player, Meeko and the logs): looks for ground up to 0x32 pixels below the actor and, when there
 * is some, stands the actor on it at once. */
void collision_actor_attach_below(OwnerState *a) {
    Probe p; int16_t x = (int16_t)((a->x >> 16) + a->anchor->x), y = (int16_t)((a->y >> 16) + a->anchor->y);
    memset(&p, 0, sizeof p);
    slope_best_init(&p.best);
    collision_slope_tree_query(&p.best, gs.level_data_a, x, y, 0, GROUND_ATTACH_DEPTH);
    collision_surface_query(&p.best, &p.hit, x, y, 0, GROUND_ATTACH_DEPTH, a->group_bit);
    p.x = x; p.y = y; p.dx = 0; p.dy = GROUND_ATTACH_DEPTH;
    if (p.best.seg || p.hit.kind != SURFACE_HIT_NONE) attach(a, &p);
}


/* ROM 0x78F12 object_move_collide */
void collision_move_actor(OwnerState *a, int16_t left, int16_t top, int16_t right, int16_t bottom) {
    Probe p;
    collision_hull_set(left, top, right, bottom);
    if (a->ground_ref) {
        if (a->events & event_bit(a)) {
            const TerrainSegment *seg = (const TerrainSegment *)a->anchor;
            if (a->anchor != &gs.camera_anchor && seg->flag == 0 && seg->dead) collision_actor_detach(a);
            else {
                GroundStep g;
                if (ground_tag(a) == GROUND_TAG_GRAB) return;
                g = ground_step(a, a->ground_ref & SLOPE_ADDR_MASK);
                a->ground_ref = g.seg;                            /* the tag is dropped, as in the original */
                if (g.result) collision_actor_detach(a);
                return;
            }
        } else collision_actor_detach(a);
    }
    probe_move(a, &p);
    if (p.best.seg) { attach(a, &p); return; }
    a->x = (int32_t)(((uint32_t)(uint16_t)(int16_t)(p.x + p.dx) << 16) | p.frac_x);
    a->y = (int32_t)(((uint32_t)(uint16_t)(int16_t)(p.y + p.dy) << 16) | p.frac_y);
}
