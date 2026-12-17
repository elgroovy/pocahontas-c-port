/* The world object list and its per-frame tick (ROM 0x75038 world_init, 0x750DC world_tick, 0x751A2 world_spawn).
 * Every level object is spawned onto one list; a frame task of priority 0x8000 runs the list once per frame (or every N frames) with the
 * world's owner state. */
#ifndef WORLD_H
#define WORLD_H
#include <stdint.h>
#include "object/object.h"

void        world_init(uint32_t start_template);   /* ROM 0x75038: clears the engine state, registers the tick task, spawns the first template (0 = none) */
Object     *world_spawn(uint32_t template_rom);     /* ROM 0x751A2 world_spawn: onto the world list */
OwnerState *world_owner(void);                      /* the owner state block of the world list (RAM -0x684E) */
Object    **world_list(void);                       /* head of the world list (RAM -0x686A) */
void        world_tick(void);                       /* ROM 0x750DC body (the registered frame task calls it) */
#endif
