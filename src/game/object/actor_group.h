/* Collision groups of actors (RAM -0x6764: 16 list heads; ROM 0x7771A object_hitbox_collide, list code in 0x7756E / 0x7787E / 0x777BE).
 * Every actor belongs to one group (a single bit in OwnerState.group_bit). An actor with a hit response is tested against the hurt boxes
 * of all actors in the groups named by its target_groups, highest group first. */
#ifndef ACTOR_GROUP_H
#define ACTOR_GROUP_H
#include "object/owner_state.h"

enum { ACTOR_GROUPS = 16 };

void actor_groups_reset(void);                         /* ROM 0x75038 clears the table */
void actor_group_insert(OwnerState *actor);            /* head insertion; no-op when group_bit is not a single set bit */
void actor_group_remove(OwnerState *actor);            /* no-op when not linked */
OwnerState *actor_group_first(unsigned group);         /* head of a group's list (walked like ROM 0x7749C) */
/* ROM 0x7771A: tests the hurt boxes of `other` against the hit boxes of `me`; on overlap raises other->hit_event in other's events and runs
 * me->hit_response(me, other). Returns 1 on a hit. */
int  actor_hitbox_collide(OwnerState *other, OwnerState *me);
/* ROM 0x77594..0x775D8: runs actor_hitbox_collide for every actor in every target group of `me` (only when it has a hit response). */
void actor_groups_collide(OwnerState *me);
#endif
