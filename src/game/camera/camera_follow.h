/* The camera that follows the player (ROM 0x766DE level_objects_init, 0x76786 camera controller update, 0x76A12 camera_follow_update,
 * 0x76CE6 camera_clamp_to_region_box, 0x76DAC frame task). The controller computes a camera movement each frame from the player's position
 * and speed (look-ahead, smoothed velocities, region boxes the camera may not cross); a frame task then applies it to plane A. */
#ifndef CAMERA_FOLLOW_H
#define CAMERA_FOLLOW_H
#include <stdint.h>
#include "object/owner_state.h"

/* ROM 0x766DE: resets the follow state and registers the frame task. region_list = ROM list of extra boxes (0 = none). */
/* the camera movement of this frame, 16.16 (RAM -0x56F6 / -0x56F2) */
void camera_follow_delta(int32_t *dx, int32_t *dy);
void camera_follow_init(uint32_t region_list);
/* ROM 0x76786: one controller step for the player actor */
void camera_follow_update(OwnerState *player);
void camera_follow_clear_look_ahead(void);           /* clears -0x5708, -0x570C, -0x5704 */
void camera_follow_prewarm(void);                    /* ROM 0x76736 */
void camera_follow_reset_look(void);                 /* ROM 0x38FA0: clears -0x570C, -0x5708, -0x5702 */
#endif
