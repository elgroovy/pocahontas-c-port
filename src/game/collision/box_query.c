#include "collision/box_query.h"
#include "collision/dynamic_box.h"
#include "object/object.h"
#include "game.h"
#include <stddef.h>

static CollisionHull hull;

/* the registers holding the actor's box in the level box query */
void collision_hull_set(int16_t left, int16_t top, int16_t right, int16_t bottom) { hull.left = left; hull.top = top; hull.right = right; hull.bottom = bottom; }
const CollisionHull *collision_hull(void) { return &hull; }

/* Level box index (level_data_b): +0 walls hit when moving left, +4 walls hit when moving right (both: one list pointer per 256 pixel
 * column), +8 ceiling list. Wall entries are 3 words {x, y_top, y_bottom}, ceiling entries {x_left, y, x_right}; a list ends with a negative x. */
enum { INDEX_LEFT_WALLS = 0, INDEX_RIGHT_WALLS = 4, INDEX_CEILINGS = 8, ENTRY_BYTES = 6, COLUMN_MASK = 0xFF00, COLUMN_SHIFT = 6 };

typedef struct BoxQuery { OwnerState *actor; int16_t x, y, w, h; int hit; } BoxQuery;

/* bset on a data register: the bit number is taken modulo 32; a negative event number means "none" */
/* raises the actor's collision event bit (+0x32) */
static void raise_collision_event(OwnerState *a) {
    if ((int8_t)a->wall_event >= 0) a->events |= 1u << (a->wall_event & 31);
}

/* signed ROM word */
static int16_t i16(uint32_t a) { return (int16_t)rom16(a); }

/* One wall that blocks the box [x, x+w] x [y, y+h] when it moves right: the wall must lie in the swept range. */
/* ROM 0x7716C: overlap test of one wall for an actor moving right */
static int wall_hits_right_mover(const BoxQuery *q, uint32_t wall, int16_t x, int16_t y) {
    int16_t wx = i16(wall), x2 = (int16_t)(x + q->w), y2 = (int16_t)(y + q->h);
    return !(x > wx) && !(x2 <= wx) && !(y >= i16(wall + 4)) && !(y2 <= i16(wall + 2));
}
/* ROM 0x77216: overlap test of one wall for an actor moving left */
static int wall_hits_left_mover(const BoxQuery *q, uint32_t wall, int16_t x, int16_t y) {
    int16_t wx = i16(wall), x2 = (int16_t)(x + q->w), y2 = (int16_t)(y + q->h);
    return !(x < wx) && !(x2 >= wx) && !(y >= i16(wall + 4)) && !(y2 <= i16(wall + 2));
}

/* ROM 0x7716C collision_box_list_hit_left: the box moves right and stops at the nearest wall */
static void wall_list_right_mover(BoxQuery *q, uint32_t list) {
    do {
        if (wall_hits_right_mover(q, list, q->x, q->y)) { raise_collision_event(q->actor); q->w = (int16_t)(i16(list) - q->x); q->hit = 1; }
        list += ENTRY_BYTES;
    } while (i16(list) >= 0);
}
/* ROM 0x77216 collision_box_list_hit_right */
static void wall_list_left_mover(BoxQuery *q, uint32_t list) {
    do {
        if (wall_hits_left_mover(q, list, q->x, q->y)) { raise_collision_event(q->actor); q->w = (int16_t)(i16(list) - q->x); q->hit = 1; }
        list += ENTRY_BYTES;
    } while (i16(list) >= 0);
}

/* Boxes of dynamic_box_object objects: two boxes each, the first facing right (y_bottom >= 0), the second facing left (flagged by a
 * negative y_bottom word whose low 15 bits are the real value; 0x8000 = unused). ROM 0x77254 / 0x77302. */
enum { DBOX_A = 0, DBOX_B = 3 };
/* box data of a list node */
static const DynamicBoxData *dynamic_box_data(const DListNode *n) { return (const DynamicBoxData *)n; }

/* ROM 0x77254 / 0x77302: clips the movement against the dynamic boxes, right and left movers */
static void dynamic_walls(BoxQuery *q, int moving_right) {
    const DListNode *n;
    for (n = dynamic_box_first(); n; n = n->next) {
        const DynamicBoxData *b = dynamic_box_data(n);
        int16_t x = (int16_t)(q->x - b->x), y = (int16_t)(q->y - b->y);
        unsigned i;
        for (i = 0; i < 2; i++) {
            const uint16_t *box = &b->box[i * 3];
            int16_t bx = (int16_t)box[0], by = (int16_t)box[1], bz = (int16_t)box[2], x2 = (int16_t)(x + q->w), y2 = (int16_t)(y + q->h);
            int hit;
            if (moving_right) {
                if (bz < 0) continue;
                hit = !(x > bx) && !(x2 <= bx) && !(y >= bz) && !(y2 <= by);
            } else {
                if (bz >= 0 || b->box[0] == 0x8000u) continue;   /* the ROM tests the first box's x word for both boxes */
                bz = (int16_t)(box[2] & 0x7FFF);
                hit = !(x < bx) && !(x2 >= bx) && !(y >= bz) && !(y2 <= by);
            }
            if (hit) { raise_collision_event(q->actor); q->w = (int16_t)(bx - x); q->hit = 1; }
        }
    }
}

/* ROM 0x773CC level_floor_clip: an upward movement stops below the ceilings */
static void clip_ceilings(uint32_t index, int16_t x, int16_t y, int16_t *dx, int16_t *dy) {
    uint32_t list = rom32(index + INDEX_CEILINGS) & 0xFFFFFF;
    int16_t bx = x, w = *dx, h = (int16_t)(*dy + hull.top), clipped, by = y;
    if (w < 0) { bx = (int16_t)(bx + w); w = (int16_t)-w; }
    bx = (int16_t)(bx + hull.left);
    w = (int16_t)(w - hull.left + hull.right);
    if (i16(list) >= 0) {
        do {
            int16_t x2 = (int16_t)(bx + w), y2 = (int16_t)(by + h), cy = i16(list + 2);
            if (!(by < cy) && !(y2 >= cy) && !(bx >= i16(list + 4)) && !(x2 <= i16(list))) h = (int16_t)(cy - by);
            list += ENTRY_BYTES;
        } while (i16(list) >= 0);
    }
    clipped = (int16_t)(h - hull.top);
    if (clipped != *dy) *dy = clipped;
}

/* runs the wall lists of the 2 columns the box can cross */
static void sweep_columns(BoxQuery *q, uint32_t table, int16_t start_x, int16_t end_x, void (*walls)(BoxQuery *, uint32_t)) {
    uint16_t c_start = (uint16_t)start_x & COLUMN_MASK, c_end = (uint16_t)end_x & COLUMN_MASK;
    if (c_start != c_end) {
        uint32_t l = rom32(table + (c_start >> COLUMN_SHIFT)) & 0xFFFFFF;
        if (l) walls(q, l);
    }
    { uint32_t l = rom32(table + (c_end >> COLUMN_SHIFT)) & 0xFFFFFF; if (l) walls(q, l); }
}

/* ROM 0x770D8 level_box_query */
int collision_level_box_query(OwnerState *actor, int16_t x, int16_t y, int16_t *dx, int16_t *dy, uint16_t groups) {
    uint32_t index = gs.level_data_b & 0xFFFFFF;
    BoxQuery q; int16_t by, bh;
    if (!gs.level_data_b) return 0;
    if (*dy < 0) clip_ceilings(index, x, y, dx, dy);
    if (*dx == 0) return 0;
    q.actor = actor; q.hit = 0;
    by = y; bh = *dy;
    if (bh < 0) { by = (int16_t)(by + bh); bh = (int16_t)-bh; }
    q.y = (int16_t)(by + hull.top);
    q.h = (int16_t)(bh - hull.top + hull.bottom);
    if (*dx > 0) {
        q.x = x; q.w = (int16_t)(*dx + hull.right);
        sweep_columns(&q, rom32(index + INDEX_RIGHT_WALLS) & 0xFFFFFF, x, (int16_t)(x + q.w), wall_list_right_mover);
        if (groups & 1) dynamic_walls(&q, 1);
        if (q.hit) *dx = (int16_t)(q.w - hull.right);
    } else {
        q.x = x; q.w = (int16_t)(*dx + hull.left);
        sweep_columns(&q, rom32(index + INDEX_LEFT_WALLS) & 0xFFFFFF, x, (int16_t)(x + q.w), wall_list_left_mover);
        if (groups & 1) dynamic_walls(&q, 0);
        if (q.hit) *dx = (int16_t)(q.w - hull.left);
    }
    return q.hit;
}
