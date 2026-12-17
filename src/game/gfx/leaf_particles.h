/* Blown leaves (ROM 0x43520..0x43F84): small groups of single tile sprites that drift along a wobbling path. */
#ifndef LEAF_PARTICLES_H
#define LEAF_PARTICLES_H
#include "core/frame_task.h"
void leaf_particles_reset(void);   /* -0x6C7A = 0: no group holds the leaf tiles */
void leaf_burst_spawn(void);       /* ROM 0x43520: twenty leaves from a pile, blown in from the left */
void leaf_gust_from_right_spawn(void); /* ROM 0x4366C (unreached) */
void leaf_task_leftward(FrameTask *task); /* ROM 0x43802 (unreached) */
void leaf_gust_spawn(void);        /* ROM 0x435C6: five leaves crossing the screen */
#endif
