/* Losing a life (ROM 0x37C68) and the lives icons shown for it (ROM 0x4A2E, frame tasks 0x4BAC / 0x4C0E). */
#include "core/frame_task.h"
#include "gfx/dma.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "player/player.h"
#include "game.h"

enum { ROM_LIFE_TILES = 0x4C86, LIFE_TILE_BYTES = 0xC0, ICON_Y = 0x90, ICON_X = 0x90, ICON_STEP = 0x10, ICON_SIZE = 0x06, ICON_PRIORITY = 0x8000,
       FRAMES_WITH_LOST = 0x5A, FRAMES_AFTER = 0x3C };

typedef struct LivesHud {
    FrameTask task;
    uint16_t vram, lives, frames;      /* lives = the count after the loss */
} LivesHud;

/* appends the icon sprites */
static void lives_emit(const LivesHud *h, unsigned count) {
    unsigned i;
    for (i = 0; i < count; i++)
        sprite_entry_append(ICON_Y, ICON_SIZE, (uint16_t)((h->vram >> 5) | gs.hud_palette | ICON_PRIORITY), (uint16_t)(ICON_X + i * ICON_STEP));
}
/* frees the tiles and ends the task */
static void lives_release(LivesHud *h) { vram_block_free(h->vram); frame_task_unregister(&h->task); }

static void lives_after_task(FrameTask *t) {                                   /* ROM 0x4C0E: the lost icon is gone */
    LivesHud *h = (LivesHud *)t;
    if (gs.engine_paused) return;
    if (--h->frames == 0 || h->lives == 0) { lives_release(h); return; }
    lives_emit(h, h->lives);
}
static void lives_task(FrameTask *t) {                                         /* ROM 0x4BAC: still with the icon about to be lost */
    LivesHud *h = (LivesHud *)t;
    if (gs.engine_paused) return;
    if (--h->frames == 0) { h->frames = FRAMES_AFTER; t->fn = lives_after_task; return; }
    lives_emit(h, (unsigned)h->lives + 1);
}

static void lives_show(void) {                                                 /* ROM 0x4A2E */
    LivesHud *h; int32_t v;
    v = vram_block_alloc(LIFE_TILE_BYTES);
    if (v == VRAM_NONE) return;
    h = (LivesHud *)frame_task_register(sizeof *h, ICON_PRIORITY, lives_task);
    if (!h) { vram_block_free((uint16_t)v); return; }
    h->vram = (uint16_t)v; h->frames = FRAMES_WITH_LOST; h->lives = gs.lives;
    dma_queue_add_bytes(DMA_VRAM, h->vram, g_rom + ROM_LIFE_TILES, LIFE_TILE_BYTES / 2);
}

/* ROM 0x37C68: the last life raises the game over flag (read by the level's watch task) instead */
void player_lose_life(void) {
    if (gs.lives == 1) { gs.death_pending = 1; return; }
    player.lives_at_start = gs.lives;
    gs.lives--;
    lives_show();
}
