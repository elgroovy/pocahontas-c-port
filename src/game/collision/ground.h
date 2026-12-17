/* Moving an actor through the level (ROM 0x78F12 object_move_collide): walls and ceilings clip the movement, the ground is a chain of slope
 * records the actor walks along, moving surfaces carry the actor with them (the actor's position is then relative to the surface's
 * terrain segment, see OwnerState.anchor). */
#ifndef GROUND_H
#define GROUND_H
#include <stdint.h>
#include "object/owner_state.h"

/* Moves the actor by its velocity. The hull is the actor's box relative to its position (left, top, right, bottom). While the actor stands
 * on something (ground_ref != 0 and its ground event bit set) it follows the slope chain; otherwise it falls/flies and may land. */
void collision_move_actor(OwnerState *actor, int16_t left, int16_t top, int16_t right, int16_t bottom);

/* ROM 0x79094 object_detach_segment: the actor no longer stands on anything and its position becomes relative to the world again */
void collision_actor_detach(OwnerState *actor);
/* ROM 0x5DE30: stands a just created actor on ground found within 0x32 pixels below it */
void collision_actor_attach_below(OwnerState *actor);
uint32_t collision_actor_land_at(OwnerState *actor, int16_t x, int16_t y, int16_t depth);   /* stands the actor on ground found within depth below (x, y); returns the slope record or 0 */
/* ROM 0x78FB6 for a known slope record: stands the actor on it at x = record origin + rel_x */
void collision_actor_stand_on_slope(OwnerState *actor, uint32_t slope_record, int16_t rel_x);
/* ROM query at (x, y) reaching (dx, depth), then 0x78FB6: stands the actor on the slope found, at its own x; returns 0 when there is none */
int collision_actor_attach_ground(OwnerState *actor, int16_t x, int16_t y, int16_t dx, int16_t depth);
/* the same with the moving surfaces (platforms, grab points) included */
int collision_actor_attach_surface(OwnerState *actor, int16_t x, int16_t y, int16_t depth);
uint32_t collision_ground_below(int16_t x, int16_t y, int16_t depth);
#endif
