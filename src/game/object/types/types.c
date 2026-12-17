#include "object/types/types.h"
#include "object/object.h"
#include "object/types/camera_controller.h"
#include "object/types/dynamic_box_object.h"
#include "object/types/moving_surface.h"
#include "object/types/pad_input_source.h"
#include "object/types/spawn_group.h"
#include "object/types/sprite_actor.h"
#include "object/types/timer_trigger.h"
#include "object/types/view_region_gate.h"

enum { TYPE_CAMERA_CONTROLLER = 4, TYPE_SPAWN_GROUP = 1, TYPE_SPAWN_GROUP_CHILD = 2, TYPE_MOVING_SURFACE = 3, TYPE_TIMER_TRIGGER = 5, TYPE_PAD_INPUT_SOURCE = 6, TYPE_SPRITE_ACTOR = 7,
       TYPE_STREAMED_SPRITE_ACTOR = 8, TYPE_VIEW_REGION_GATE = 9, TYPE_MOVING_SURFACE_B = 10, TYPE_DYNAMIC_BOX = 11, TYPE_RANDOM_TIMER_TRIGGER = 12 };

/* ROM 0x270FD6: fills the object type table as the ROM table does */
void object_types_register_all(void) {
    object_type_register(TYPE_SPAWN_GROUP, &objtype_spawn_group);
    object_type_register(TYPE_SPAWN_GROUP_CHILD, &objtype_spawn_group_child);
    object_type_register(TYPE_CAMERA_CONTROLLER, &objtype_camera_controller);
    object_type_register(TYPE_MOVING_SURFACE, &objtype_moving_surface);
    object_type_register(TYPE_TIMER_TRIGGER, &objtype_timer_trigger);
    object_type_register(TYPE_PAD_INPUT_SOURCE, &objtype_pad_input_source);
    object_type_register(TYPE_SPRITE_ACTOR, &objtype_sprite_actor);
    object_type_register(TYPE_STREAMED_SPRITE_ACTOR, &objtype_streamed_sprite_actor);
    object_type_register(TYPE_VIEW_REGION_GATE, &objtype_view_region_gate);
    object_type_register(TYPE_MOVING_SURFACE_B, &objtype_moving_surface_b);
    object_type_register(TYPE_DYNAMIC_BOX, &objtype_dynamic_box_object);
    object_type_register(TYPE_RANDOM_TIMER_TRIGGER, &objtype_random_timer_trigger);
}
