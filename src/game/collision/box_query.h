/* Wall and ceiling collision of actors against the level's box lists (ROM 0x770D8 level_box_query, 0x773CC level_floor_clip,
 * 0x7716C / 0x77216 wall lists, 0x77254 / 0x77302 dynamic boxes). A movement (dx, dy) of an actor box (the "hull") placed at (x, y) is
 * clipped so that the box does not enter a wall; a hit raises the actor's collision event bit. */
#ifndef BOX_QUERY_H
#define BOX_QUERY_H
#include <stdint.h>
#include "object/owner_state.h"

/* The hull of the actor being moved, relative to its position (RAM -0x56D8..-0x56D2): left <= 0 <= right, top < bottom. */
typedef struct CollisionHull { int16_t left, top, right, bottom; } CollisionHull;

void collision_hull_set(int16_t left, int16_t top, int16_t right, int16_t bottom);
const CollisionHull *collision_hull(void);

/* Clips *dx and *dy (ROM 0x770D8). `groups` = collision group bit of the actor (bit 0 also enables the dynamic boxes). Returns non-zero when
 * a wall stopped the horizontal movement. */
int collision_level_box_query(OwnerState *actor, int16_t x, int16_t y, int16_t *dx, int16_t *dy, uint16_t groups);
#endif
