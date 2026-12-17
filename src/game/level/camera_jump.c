/* The camera jump (ROM 0x2550 .. 0x27BC). The camera follow keeps running while the screen fades out. */
#include "level/camera_jump.h"
#include "level/level.h"
#include "level/tile_stream.h"
#include "camera/camera_follow.h"
#include "core/frame_task.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "player/player.h"
#include "game.h"
#include <stddef.h>

enum {
    TASK_PRIORITY = 0x8000, VIEW_W = 0x140, VIEW_H = 0xE0, FAR_X = 0x140, FAR_Y = 0xE0, COLOURS = 0x40,
    LEVEL_3 = 3, LEVEL_3_FAR_X = 0xA00, PLAYER_SLOT = 1, UNDERWATER_SLOT = 2, DRY_SLOT = 4
};

static int16_t target_x, target_y;   /* -0x6E7E / -0x6E7C */
static uint8_t deferred;             /* -0x6E73: a jump is waiting for the fade in to finish */

/* C only: remembers where the camera has to go */
static void set_target(int x, int y) { target_x = (int16_t)x; target_y = (int16_t)y; }

/* C only: absolute distance of two 16 bit positions */
static uint16_t distance(int a, int b) { int16_t d = (int16_t)(a - b); return (uint16_t)(d < 0 ? -d : d); }

/* ROM 0x27A2: once the new view has faded in, the fade to black counts as finished again */
static void fade_in_wait_task(FrameTask *t) {
    if (!gs.fade_done[FADE_IN_FROM_BLACK]) return;
    gs.fade_done[FADE_TO_BLACK] = 0xFF;
    frame_task_unregister(t);
}

/* ROM 0x2622: with the screen black, moves the camera and rebuilds everything that depends on its position */
static void rebuild_task(FrameTask *t) {
    Plane *a = &planes[PLANE_A];
    if (!gs.fade_done[FADE_TO_BLACK]) return;
    palette_slot_copy(PLAYER_SLOT, gs.player_character_id == 1 && player.underwater ? UNDERWATER_SLOT : DRY_SLOT);
    gs.camera_x = (int16_t)(target_x & ~7); gs.camera_y = (int16_t)(target_y & ~7);
    plane_set_x_px(a, gs.camera_x); plane_set_y_px(a, gs.camera_y);
    /* the ROM also raises -0x6877 here (cleared at the end); nothing reads it */
    tile_stream_restart();
    camera_follow_prewarm();
    dma_queue_flush();
    plane_view_init(a, VIEW_W, VIEW_H);
    gs.level3_far_area = gs.level_number == LEVEL_3 && gs.camera_x > LEVEL_3_FAR_X ? 0xFF : 0;
    gs.actor_palette_refresh = 0xFF;
    gs.palette_fade_level = 0xE;
    gs.fade_done[FADE_IN_FROM_BLACK] = 0;
    palette_slots_release_all();
    palette_set_acquire(PLAYER_SLOT, 0);
    tile_stream_update(gs.camera_x + 0xA0, gs.camera_y + 0x70, 0x7FFE);
    dma_queue_flush();
    plane_fill_view(a);
    camera_scroll_restart();
    dma_queue_flush();
    tile_stream_update(gs.camera_x + 0xA0, gs.camera_y + 0x70, 0x7FFE);
    camera_scroll_update();
    dma_queue_flush();
    fade_start(FADE_IN_FROM_BLACK, NULL, 0, COLOURS, 1);
    frame_task_register(sizeof(FrameTask), TASK_PRIORITY, fade_in_wait_task);
    camera_follow_clear_look_ahead();
    gs.camera_jump_pending = 0;
    frame_task_unregister(t);
}

/* C only: the start of a jump, shared by 0x2550 and 0x2564 (ROM 0x2594) */
static void fade_out(int x, int y) {
    gs.camera_jump_pending = 0xFF;
    frame_task_register(sizeof(FrameTask), TASK_PRIORITY, rebuild_task);
    set_target(x, y);
    fade_start(FADE_TO_BLACK, NULL, 0, COLOURS, 1);
}

/* ROM 0x25FC: repeats the request once the fade in that blocked it is over */
static void deferred_task(FrameTask *t) {
    if (!gs.fade_done[FADE_IN_FROM_BLACK]) return;
    frame_task_unregister(t);
    camera_jump_to_if_far(target_x, target_y);
    deferred = 0;
}

/* C only: a request while a fade in runs (ROM 0x25CC) */
static void defer(int x, int y) {
    if (!deferred) {
        frame_task_register(sizeof(FrameTask), TASK_PRIORITY, deferred_task);
        deferred = 0xFF;
    }
    set_target(x, y);
}

void camera_jump_to(int x, int y) {                  /* ROM 0x2550 */
    if (gs.camera_jump_pending) set_target(x, y);
    else if (gs.fade_done[FADE_IN_FROM_BLACK]) fade_out(x, y);
    else defer(x, y);
}

void camera_jump_to_if_far(int x, int y) {           /* ROM 0x2564 */
    if (gs.camera_jump_pending) set_target(x, y);
    else if (!gs.fade_done[FADE_IN_FROM_BLACK]) defer(x, y);
    else if (distance(x, gs.camera_x) > FAR_X || distance(y, gs.camera_y) >= FAR_Y) fade_out(x, y);
}
