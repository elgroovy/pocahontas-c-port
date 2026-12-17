#include "object/world.h"
#include "collision/terrain_segment.h"
#include "object/actor_group.h"
#include "collision/surface.h"
#include "collision/dynamic_box.h"
#include "core/frame_task.h"
#include "gfx/sprite.h"
#include "game.h"
#include <string.h>

enum { WORLD_TICK_PRIORITY = 0x8000, DEBUG_COLOUR_TICK = 0x0888 };

static Object     *list_head;
static OwnerState  owner;

/* the world list's minimal actor block (-0x684E) */
OwnerState *world_owner(void) { return &owner; }
/* head of the world object list */
Object    **world_list(void) { return &list_head; }

/* ROM 0x750DC */
void world_tick(void) {
    if (gs.engine_paused) return;
    gfx_debug_flash(DEBUG_COLOUR_TICK);
    gs.engine_ticks++;
    if (--gs.engine_divider) return;
    gs.engine_divider = gs.engine_divider_reload;
    gs.actor_origin_x = gs.camera_anchor.x; gs.actor_origin_y = gs.camera_anchor.y;
    terrain_segments_collect();
    gs.actors_drawn = 0;
    object_run_list(&list_head, &owner);
    gs.actor_palette_refresh = 0;
    gfx_debug_flash(DEBUG_COLOUR_TICK);
}

/* ROM 0x750DC: world_tick: the frame task that runs the world list */
static void tick_task(FrameTask *task) { (void)task; world_tick(); }

/* ROM 0x751A2 */
Object *world_spawn(uint32_t template_rom) { return object_spawn_to_list(template_rom, &list_head, &owner); }

/* ROM 0x75038 */
void world_init(uint32_t start_template) {
    gs.debug_flash_enable = 0; gs.engine_paused = 0; gs.actor_palette_refresh = 0;
    list_head = 0; terrain_segments_reset(); actor_groups_reset(); gs.group_count = 0;
    surface_lists_reset(); dynamic_boxes_reset();
    object_system_init();
    frame_task_register(sizeof(FrameTask), WORLD_TICK_PRIORITY, tick_task);
    gs.actor_origin_x = gs.actor_origin_y = 0; gs.camera_anchor.x = gs.camera_anchor.y = 0; gs.engine_ticks = 0;
    memset(&owner, 0, sizeof owner); owner.layer = SPRITE_LAYER_DEFAULT;
    gs.engine_divider = gs.engine_divider_reload = 1;
    if (start_template) world_spawn(start_template);
}
