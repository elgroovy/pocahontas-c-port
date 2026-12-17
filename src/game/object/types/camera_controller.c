/* Object type 4: camera controller (update ROM 0x76786, the follow logic is in camera/camera_follow.c).
 * The ROM's suspend and resume entries (0x76DCC / 0x76DCA) are illegal instructions, so a camera object is never suspended. */
#include "object/types/camera_controller.h"
#include "camera/camera_follow.h"
#include "game.h"

/* ROM 0x76786: update of the camera controller object */
static int camera_update(Object *self, Object **link, OwnerState *owner) { (void)self; (void)link; camera_follow_update(owner); return OBJECT_NEXT; }
/* ROM 0x76DA6: init of the camera controller object */
static void camera_init(Object *self, uint32_t tpl, OwnerState *owner) { (void)owner; object_init_header(self, tpl); }
const ObjectType objtype_camera_controller = { camera_update, object_destroy_default, object_suspend_default, object_resume_default, camera_init };
