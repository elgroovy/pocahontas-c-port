/* While tile source 38 of the level is in view, sprites with a four frame cycle are drawn over it, in that source's palette line. */
#include "gfx/scenery_anim.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "level/tile_stream.h"
#include "core/frame_task.h"
#include "game.h"

enum {
    SCENERY_SOURCE = 0x26, PRIORITY = 0x8000, TILE_BYTES = 0x380, FRAME_DELAY = 6, NONE = 0xFFFF,
    ROM_SMALL_FRAMES = 0x34420, ROM_WIDE_FRAMES = 0x344A8, ROM_BIG_FRAMES = 0x34218,        /* 1, 2 and 4 tiles per frame */
    ROM_SMALL_SPOTS = 0x341B6, ROM_WIDE_SPOTS = 0x341D4, ROM_BIG_SPOTS = 0x341A4,           /* (x, y) lists ended by 0x8000 */
    LIST_END = 0x8000, SIZE_2x1 = 0x04, SIZE_2x2 = 0x05
};

typedef struct SceneryTask { FrameTask base; uint16_t tiles; uint8_t frame, delay; } SceneryTask;

/* draws one sprite size at every listed spot on screen */
static void draw_spots(uint32_t list, uint8_t size, uint16_t attr, int margin_x, int margin_y) {
    for (; rom16(list) != LIST_END; list += 4) {
        int16_t x = (int16_t)(rom16(list) - gs.camera_x), y = (int16_t)(rom16(list + 2) - gs.camera_y);
        if (x <= -margin_x || x >= 0x140 || y <= -margin_y || y >= 0xE0) continue;
        sprite_entry_append((uint16_t)(y + 0x80), size, attr, (uint16_t)(x + 0x80));
    }
}

/* ROM 0x33EB0 */
static void scenery_task(FrameTask *task) {
    SceneryTask *t = (SceneryTask *)task; uint16_t attr;
    if (gs.engine_paused) return;
    if (!tile_stream_in_view(SCENERY_SOURCE)) {
        if (t->tiles != NONE) { vram_block_free(t->tiles); t->tiles = NONE; }
        return;
    }
    if (t->tiles == NONE) {
        int32_t at = vram_block_alloc(TILE_BYTES);
        if (at == VRAM_NONE) return;
        t->tiles = (uint16_t)at; t->frame = 0; t->delay = 1;
    }
    sprite_layer_begin(0);
    if (--t->delay == 0) {
        uint32_t off;
        t->delay = FRAME_DELAY;
        t->frame = (uint8_t)((t->frame + 1) & 3);
        off = (uint32_t)t->frame << 5;
        dma_queue_add_bytes(DMA_VRAM, t->tiles, g_rom + ROM_SMALL_FRAMES + off, 0x10);
        dma_queue_add_bytes(DMA_VRAM, (uint16_t)(t->tiles + 0x20), g_rom + ROM_WIDE_FRAMES + off * 2, 0x20);
        dma_queue_add_bytes(DMA_VRAM, (uint16_t)(t->tiles + 0x60), g_rom + ROM_BIG_FRAMES + off * 4, 0x40);
    }
    attr = (uint16_t)((t->tiles >> 5) | (tile_stream_tile_base(SCENERY_SOURCE) & 0x6000) | 0x8000);
    draw_spots(ROM_SMALL_SPOTS, 0, attr, 8, 8);
    draw_spots(ROM_WIDE_SPOTS, SIZE_2x1, (uint16_t)(attr + 1), 0x10, 8);
    draw_spots(ROM_BIG_SPOTS, SIZE_2x2, (uint16_t)(attr + 3), 0x10, 0x10);
}

/* ROM 0x33E7E */
void level_scenery_anim_start(void) {
    SceneryTask *t = (SceneryTask *)frame_task_register(sizeof *t, PRIORITY, scenery_task);
    if (t) t->tiles = NONE;
}
