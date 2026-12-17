/* Bubbles: up to 16 single tile sprites drifting inside water areas, each easing to its area's speed and wobbling on a sine. They run while
 * Pocahontas is under water (or through a camera region transition). A bubble that leaves the water or the screen is placed again: near one of
 * the listed points, or at the edge the camera is moving towards. */
#include "gfx/bubbles.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "camera/camera_follow.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "player/player.h"
#include "game.h"

enum {
    ROM_SINE = 0xBD0AE, ROM_BUBBLE_TILES = 0x7152E, TILE_BYTES = 0x100, PRIORITY = 0x8000, BUBBLE_MAX = 16, AREA_SIZE = 0x10, LIST_END = 0x8000,
    PHASE_STEP = 0x51, PHASE_SPREAD = 0x135, X_EASE = 0x2000, Y_EASE = 0x200
};

typedef struct Bubble { int32_t x, y, vx, vy; } Bubble;
typedef struct BubbleTask {
    FrameTask base;
    uint32_t points, areas;
    uint16_t phase, active, max, point_count, tiles;
    uint8_t  running;
    Bubble   list[BUBBLE_MAX];
} BubbleTask;

/* sets the whole pixel part of a position */
static void set_position(Bubble *b, int16_t x, int16_t y) {
    b->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)b->x & 0xFFFF));
    b->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)b->y & 0xFFFF));
}

/* ROM 0x713BA: places a bubble again. The original stores the screen position it has just tested in the world coordinates (kept). */
static void respawn(BubbleTask *t, unsigned i) {
    Bubble *b = &t->list[i];
    uint32_t p = t->points + 4u * random_below(t->point_count);
    int16_t x = (int16_t)(rom16(p) + random_below(0x10) - 8), y = (int16_t)(rom16(p + 2) + random_below(0x10) - 8);
    x = (int16_t)(x - gs.camera_x);
    if (x >= 0) {
        y = (int16_t)(y - gs.camera_y);
        if (y >= 0 && (uint16_t)x <= 0x1C0 && (uint16_t)y <= 0x160) {
            set_position(b, x, y); b->vx = 0; b->vy = 0x8000;
            return;
        }
    }
    {
        int32_t dx, dy; uint16_t r = random_below(0x1F4);
        camera_follow_delta(&dx, &dy);
        if (r <= 0x140 || (dx >> 16) == 0) {
            x = (int16_t)(r + gs.camera_x + 0x40);
            y = (int16_t)(gs.camera_y + ((dy >> 16) < 0 ? 0 : 0x100));
        } else {
            y = (int16_t)(random_below(0xE0) + 0x38 + gs.camera_x);
            x = (dx >> 16) < 0 ? 0x38 : 0x180;
        }
        set_position(b, x, y); b->vx = 0; b->vy = 0x8000;
    }
}

/* ROM 0x714A8..0x71524: scatters half below the screen and half above it */
static void scatter(BubbleTask *t) {
    unsigned i = 0, n, half;
    t->active = t->max;
    for (n = t->max >> 1; n; n--, i++)
        set_position(&t->list[i], (int16_t)(random_below(0x140) + gs.camera_x), (int16_t)(random_below(0x40) + gs.camera_y + 0x100));
    half = (t->max >> 1) + (t->max & 1);
    for (n = half; n && i < BUBBLE_MAX; n--, i++) {
        int16_t x = (int16_t)(random_below(0x140) + gs.camera_x);
        set_position(&t->list[i], x, (int16_t)(random_below(0x40) + gs.camera_y - 0x40));
    }
}

/* ROM 0x71278..0x713B4: one frame of the bubbles */
static void drift(BubbleTask *t) {
    uint16_t phase = t->phase; unsigned i = 0;
    t->phase = (uint16_t)(t->phase + PHASE_STEP);
    do {
        Bubble *b = &t->list[i];
        int16_t x = (int16_t)(b->x >> 16), y = (int16_t)((b->y >> 16) - (int16_t)((i & 7) * 4));
        uint32_t a;
        for (a = t->areas; rom16(a) != LIST_END; a += AREA_SIZE)
            if (x > (int16_t)rom16(a) && x < (int16_t)rom16(a + 4) && y > (int16_t)rom16(a + 2) && y <= (int16_t)rom16(a + 6)) break;
        if (rom16(a) != LIST_END) {
            int32_t bx = b->x + (int16_t)((int16_t)rom16(ROM_SINE + (phase & 0x7FE)) >> 2);
            int32_t by = b->y + (int16_t)((int16_t)rom16(ROM_SINE + ((phase + 0x1E0) & 0x7FE)) >> 2);
            int16_t sx, sy;
            b->vx += b->vx >= (int32_t)rom32(a + 8) ? -X_EASE : X_EASE;
            b->vy += b->vy >= (int32_t)rom32(a + 12) ? -Y_EASE : Y_EASE;
            b->x = bx + b->vx;
            b->y = by + b->vy - (int32_t)(((i & 7) << 13) + 0x8000);
            sx = (int16_t)((int16_t)(b->x >> 16) - gs.camera_x);
            sy = (int16_t)((int16_t)(b->y >> 16) - gs.camera_y);
            if (sx < 0 || sy < 0 || (uint16_t)sx > 0x1C0 || (uint16_t)sy > 0x160) respawn(t, i);
            else sprite_entry_append((uint16_t)(sy + 0x60), 0, (uint16_t)((uint16_t)((i & 7) + t->tiles) | gs.hud_palette), (uint16_t)(sx + 0x60));
        } else respawn(t, i);
        phase = (uint16_t)(phase + PHASE_SPREAD);
    } while (++i < t->active && i < BUBBLE_MAX);
}

/* ROM 0x71224, 0x71244, 0x71490 */
static void bubble_task(FrameTask *task) {
    BubbleTask *t = (BubbleTask *)task;
    if (t->running) {
        if (gs.engine_paused) return;
        if (!player.underwater || (gs.player_character_id != 1 && !gs.camera_jump_pending)) { t->running = 0; return; }
        drift(t);
    } else if (gs.player_character_id == 1 && player.underwater) {
        t->running = 1;
        scatter(t);
    }
}

/* ROM 0x710B4 */
void bubbles_start(uint32_t point_list, uint32_t area_list, uint16_t count) {
    BubbleTask *t; int32_t at; uint32_t p;
    t = (BubbleTask *)frame_task_register(sizeof *t, PRIORITY, bubble_task);
    if (!t) return;
    t->points = point_list; t->areas = area_list;
    t->max = (uint16_t)(count - 1);
    for (p = point_list; rom32(p); p += 4) t->point_count++;
    at = vram_block_alloc(TILE_BYTES);
    if (at == VRAM_NONE) { frame_task_unregister(&t->base); return; }
    t->tiles = (uint16_t)(at >> 5);
    dma_queue_add_bytes(DMA_VRAM, (uint16_t)at, g_rom + ROM_BUBBLE_TILES, TILE_BYTES / 2);
}
