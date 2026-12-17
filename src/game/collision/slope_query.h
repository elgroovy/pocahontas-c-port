/* Searching the slopes an actor can land on while it moves: the level's k-d tree of slope records (ROM 0x77A04 level_collision_query),
 * the slope lists of moving surfaces (ROM 0x77A7E object_list_box_query, 0x7654E surface_query). The best candidate is the
 * slope the movement crosses from above. */
#ifndef SLOPE_QUERY_H
#define SLOPE_QUERY_H
#include <stdint.h>
#include "collision/surface.h"

typedef struct SlopeBest {
    uint32_t seg;               /* ROM address of the best slope record (0 = none; top byte 0xFF = a grab point was found) */
    uint16_t score;             /* 0xFFFF = not computed yet */
    uint16_t aux;               /* x offset of the position along the best slope (relative to its start) */
} SlopeBest;

typedef enum { SURFACE_HIT_NONE = 0, SURFACE_HIT_SLOPE = 1, SURFACE_HIT_GRAB = 2 } SurfaceHitKind;
typedef struct SurfaceHit { SurfaceHitKind kind; Surface *surface; } SurfaceHit;

void slope_best_init(SlopeBest *best);
/* Walks the tree at `node` (ROM address) for the box (x, y, dx, dy) */
void collision_slope_tree_query(SlopeBest *best, uint32_t node, int16_t x, int16_t y, int16_t dx, int16_t dy);
/* Tests the slopes of a zero-terminated list of record addresses */
void collision_slope_list_query(SlopeBest *best, uint32_t list, int16_t x, int16_t y, int16_t dx, int16_t dy);
/* Moving surfaces of both lists whose group mask matches */
void collision_surface_query(SlopeBest *best, SurfaceHit *hit, int16_t x, int16_t y, int16_t dx, int16_t dy, uint16_t groups);
#endif
