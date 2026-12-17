/* Floating pickups.
 * Glide charges: {camera x min, camera y min, x, y} records, preceded by the count - 1. One is alive while the camera is between the minimum and
 * its position; with the glide ability, Pocahontas or Meeko touching it adds a charge. It bobs on a figure of eight with a trail of sparkles.
 * Collection pieces: {x, y, bit} records ended by a negative word; touching one records its bit and slides in the picture of the set. */
#include "level/pickups.h"
#include "gfx/sprite.h"
#include "gfx/sprite_task.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "core/frame_task.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    ROM_SINE = 0xBD0AE, ROM_SPARKLE_ANIM = 0x289280, SPARKLE_ATTR = 0x10, SPARKLE_LAYER = 0xC8, SPARKLE_BIAS = 4, PRIORITY = 0x8000,
    /* glide charges */
    ROM_GLIDE_LISTS = 0x331C4, ROM_GLIDE_FRAME_ORDER = 0x3335A, ROM_GLIDE_FRAMES = 0x337D6, ROM_GLIDE_SPARKLE_TILES = 0x33DDE,
    GLIDE_TILE_BYTES = 0x120, GLIDE_FRAME_BYTES = 0x80, GLIDE_SPARKLE_BYTES = 0xA0, GLIDE_SPIN_STEP = 0x10, GLIDE_TRAIL = 5, GLIDE_MAX = 4,
    ROM_MEEKO_ITEM_TILES = 0x5F24A, MEEKO_ITEM_BYTES = 0x80, MEEKO_ITEM_REACH = 0x10, SOUND_MEEKO_ITEM = 0x28,
    GLIDE_ABILITY = 0x80, SIZE_2x2 = 0x05, SOUND_GLIDE_PICKUP = 0x51,
    /* collection pieces */
    ROM_PIECE_LISTS = 0x34E66, ROM_PIECE_FRAME_ORDER = 0x35016, ROM_PIECE_FRAMES = 0x355D4, PIECE_FRAME_COUNT = 0xF, PIECE_FRAME_BYTES = 0x80,
    PIECE_DELAY = 6, SOUND_PIECE_PICKUP = 0x54,
    /* the picture of the set */
    ROM_PICTURE_BASE = 0x3585C, ROM_PICTURE_PARTS = 0x35A5C, PICTURE_PARTS = 5, PICTURE_BYTES = 0x200, PICTURE_REST = 0x500000, PICTURE_HOLD = 0x64,
    PICTURE_LAYER = 0xE0, SIZE_4x4 = 0x0F
};

/* the ROM sine table */
static int16_t sine(uint16_t angle) { return (int16_t)rom16(ROM_SINE + (angle & 0x7FE)); }
/* actor x in the world */
static int16_t world_x(const OwnerState *a) { return (int16_t)((int16_t)(a->x >> 16) + a->anchor->x); }
/* actor y in the world */
static int16_t world_y(const OwnerState *a) { return (int16_t)((int16_t)(a->y >> 16) + a->anchor->y); }

/* ROM 0x33638 and 0x352AC: the burst where a pickup was taken */
static void sparkle(int16_t x, int16_t y, uint8_t sound) {
    SpriteTask *s = sprite_task_spawn(ROM_SPARKLE_ANIM, x, y, SPARKLE_ATTR, SPARKLE_LAYER);
    if (s && sound != SOUND_MEEKO_ITEM) s->sa.timer_bias = SPARKLE_BIAS;
    if (gs.sfx_enabled) audio_effect_play(sound);
}

typedef struct GlideTask { FrameTask base; uint32_t list; uint16_t tiles, last_angle, angle; uint8_t has_tiles; } GlideTask;

/* ROM 0x3326E */
static void glide_task(FrameTask *task) {
    GlideTask *t = (GlideTask *)task; uint32_t rec; int i, last; uint16_t tile = 0;
    if (gs.engine_paused) return;
    t->angle = (uint16_t)(t->angle + GLIDE_SPIN_STEP);
    last = (int16_t)rom16(t->list);
    for (rec = t->list + 2, i = last; i >= 0; i--, rec += 8) {
        int16_t x = (int16_t)rom16(rec + 4), y = (int16_t)rom16(rec + 6);
        uint16_t a, bx, by, n; uint8_t frame; int16_t sx, sy;
        if (gs.glide_pickups_taken & (1u << i)) continue;
        if (!(gs.camera_x > (int16_t)rom16(rec) && gs.camera_y > (int16_t)rom16(rec + 2) && gs.camera_x < x && gs.camera_y < y)) continue;
        if (gs.player_flags & GLIDE_ABILITY) {
            int taken = 0; int16_t dx, dy;
            if (player.object) {
                dx = (int16_t)(world_x(player.object) + 0x18 - x); dy = (int16_t)(world_y(player.object) - y);
                taken = dx >= 0 && (uint16_t)dx < 0x30 && dy >= 0 && dy < 0x46;
            }
            if (!taken && gs.meeko_actor) {
                dx = (int16_t)(world_x(gs.meeko_actor) + 0x18 - x); dy = (int16_t)(world_y(gs.meeko_actor) - y);
                taken = dx >= 0 && dx < 0x30 && dy >= 0 && dy < 0x3C;
            }
            if (taken) {
                gs.glide_pickups_taken |= 1u << i;
                if (gs.glide_charges != GLIDE_MAX) gs.glide_charges++;
                sparkle((int16_t)((sine((uint16_t)(t->angle + 0x300)) >> 10) + x), (int16_t)((sine((uint16_t)(2 * t->angle + 0x600)) >> 11) + y), SOUND_GLIDE_PICKUP);
            }
        }
        if (!t->has_tiles) {                                                                 /* ROM 0x334D0 */
            int32_t at = vram_block_alloc(GLIDE_TILE_BYTES);
            t->last_angle = 0xFFFF;
            if (at != VRAM_NONE) {
                t->has_tiles = 1; t->tiles = (uint16_t)at;
                dma_queue_add_bytes(DMA_VRAM, (uint16_t)(at + GLIDE_FRAME_BYTES), g_rom + ROM_GLIDE_SPARKLE_TILES, GLIDE_SPARKLE_BYTES / 2);
            }
        }
        if (!t->has_tiles) continue;
        frame = rom8(ROM_GLIDE_FRAME_ORDER + ((t->angle >> 5) & 0x3F));                      /* ROM 0x3339A */
        if (frame != rom8(ROM_GLIDE_FRAME_ORDER + ((t->last_angle >> 5) & 0x3F))) {
            t->last_angle = t->angle;
            dma_queue_add_bytes(DMA_VRAM, t->tiles, g_rom + ROM_GLIDE_FRAMES + (uint32_t)frame * GLIDE_FRAME_BYTES, GLIDE_FRAME_BYTES / 2);
        }
        tile = (uint16_t)((t->tiles >> 5) | gs.hud_palette);
        a = t->angle;
        bx = (uint16_t)((a + 0x300) & 0x7FE); by = (uint16_t)((a * 2 + 0x600) & 0x7FE);
        sx = (int16_t)((sine(bx) >> 10) + x + 0x80 - gs.camera_x);
        sy = (int16_t)((sine(by) >> 11) + y + 0x80 - gs.camera_y);
        sprite_entry_append((uint16_t)sy, SIZE_2x2, tile, (uint16_t)sx);
        {                                                                                    /* the trail */
            uint16_t phase = (uint16_t)((bx & 0x3F) >> 5), spark = (uint16_t)(tile + 4);
            for (n = 0; n < GLIDE_TRAIL; n++, phase += 2, spark++, bx = (uint16_t)(bx - 0x40), by = (uint16_t)(by - 0x80)) {
                bx &= 0x7C0; by &= 0x780;
                sx = (int16_t)((sine(bx) >> 10) + x + 0x84 - gs.camera_x);
                sy = (int16_t)((sine(by) >> 11) + y + 0x84 - gs.camera_y + phase);
                sprite_entry_append((uint16_t)sy, 0, spark, (uint16_t)sx);
            }
        }
    }
}

/* ROM 0x331B2 */
void level_glide_pickups_start(void) {
    uint32_t list = rom32(ROM_GLIDE_LISTS + gs.level_number * 4u); GlideTask *t;
    if (!list) return;
    t = (GlideTask *)frame_task_register(sizeof *t, PRIORITY, glide_task);
    if (!t) return;
    t->list = list; t->last_angle = 0x400;
    gs.glide_pickups_taken = 0;
}

typedef struct PictureTask { FrameTask base; uint16_t tiles; int32_t y; uint8_t phase; uint8_t pixels[PICTURE_BYTES]; } PictureTask;

/* ROM 0x35532: lays the parts collected so far over the empty picture. The original's mask registers are not cleared between words, which is
 * kept (they start at zero here; in the ROM they hold whatever the caller left). */
static void picture_build(uint8_t *out, uint16_t pieces) {
    uint32_t mask = 0, high = 0; unsigned part, i;
    for (i = 0; i < PICTURE_BYTES; i++) out[i] = rom8(ROM_PICTURE_BASE + i);
    for (part = 0; part < PICTURE_PARTS; part++, pieces >>= 1) {
        if (!(pieces & 1)) continue;
        for (i = 0; i < PICTURE_BYTES; i += 4) {
            uint32_t src = rom32(ROM_PICTURE_PARTS + part * PICTURE_BYTES + i), low, upper, dst;
            if (!src) continue;
            low = (src & 0x0F0F0F0Fu) << 2; upper = (src & 0xF0F0F0F0u) << 2;
            mask |= low; mask |= mask >> 1; mask &= 0x0F0F0F0Fu;
            high |= upper; high |= high >> 1; high &= 0xF0F0F0F0u;
            mask = ~(mask | high);
            dst = ((uint32_t)out[i] << 24) | ((uint32_t)out[i + 1] << 16) | ((uint32_t)out[i + 2] << 8) | out[i + 3];
            dst = (dst & mask) | src;
            out[i] = (uint8_t)(dst >> 24); out[i + 1] = (uint8_t)(dst >> 16); out[i + 2] = (uint8_t)(dst >> 8); out[i + 3] = (uint8_t)dst;
        }
    }
}

/* ROM 0x35344..0x3540A: the picture slides in from the top, waits and slides out */
static void picture_task(FrameTask *task) {
    PictureTask *p = (PictureTask *)task;
    if (gs.engine_paused) return;
    if (p->phase == 0) {
        p->y += (PICTURE_REST - p->y) >> 3;
        if ((uint16_t)(p->y >> 16) >= 0x4F) { p->phase = 1; task->timer = PICTURE_HOLD; }
    } else if (p->phase == 1) {
        if (!task->timer) p->phase = 2;
    } else {
        p->y -= p->y >> 3;
        if ((uint16_t)(p->y >> 16) <= 1) { vram_block_free(p->tiles); frame_task_unregister(task); return; }
    }
    sprite_layer_begin(PICTURE_LAYER);
    sprite_entry_append((uint16_t)((p->y >> 16) + 0x60), SIZE_4x4, (uint16_t)(0x8000 | (p->tiles >> 5) | gs.hud_palette), 0xA0);
}

/* ROM 0x352F2 */
static void picture_show(void) {
    PictureTask *p = (PictureTask *)frame_task_register(sizeof *p, PRIORITY, picture_task);
    int32_t at;
    if (!p) return;
    at = vram_block_alloc(PICTURE_BYTES);
    if (at == VRAM_NONE) { frame_task_unregister(&p->base); return; }
    p->tiles = (uint16_t)at;
    picture_build(p->pixels, gs.collected_pieces);
    dma_queue_add_bytes(DMA_VRAM, p->tiles, p->pixels, PICTURE_BYTES / 2);
}

typedef struct PieceTask { FrameTask base; uint32_t list; uint16_t tiles; uint8_t has_tiles, frame; int8_t delay; } PieceTask;

/* ROM 0x34EA4 */
static void piece_task(FrameTask *task) {
    PieceTask *t = (PieceTask *)task; uint32_t rec; unsigned on_screen = 0;
    int16_t px = 0, py = 0, mx = 0, my = 0;
    if (gs.engine_paused) return;
    if (player.object) { px = (int16_t)(world_x(player.object) - gs.camera_x - 0x24); py = (int16_t)(world_y(player.object) - gs.camera_y - 0x4C); }
    if (gs.meeko_actor) { mx = (int16_t)(world_x(gs.meeko_actor) - gs.camera_x - 0x2E); my = (int16_t)(world_y(gs.meeko_actor) - gs.camera_y - 0x24); }
    for (rec = t->list; !(rom16(rec) & 0x8000); rec += 6) {
        int16_t x, y, dx, dy; uint16_t bit = rom16(rec + 4); int taken;
        if (bit & gs.collected_pieces) continue;
        x = (int16_t)(rom16(rec) - gs.camera_x); if (x < 0 || (uint16_t)x > 0x170) continue;
        y = (int16_t)(rom16(rec + 2) - gs.camera_y); if (y < 0 || (uint16_t)y > 0xF0) continue;
        on_screen++;
        dx = (int16_t)(x - mx); dy = (int16_t)(y - my);
        taken = (uint16_t)dx <= 0x3C && dy >= 0 && (uint16_t)dy < 0x1E;
        if (!taken) { dx = (int16_t)(x - px); dy = (int16_t)(y - py); taken = dx >= 0 && (uint16_t)dx <= 0x28 && dy >= 0 && (uint16_t)dy <= 0x50; }
        if (taken) {
            gs.collected_pieces |= bit;
            sparkle((int16_t)(x + gs.camera_x), (int16_t)(y + gs.camera_y), SOUND_PIECE_PICKUP);
            picture_show();
        }
        if (!t->has_tiles) {                                                                 /* ROM 0x35154 */
            int32_t at = vram_block_alloc(PIECE_FRAME_BYTES);
            if (at == VRAM_NONE) continue;
            t->has_tiles = 1; t->tiles = (uint16_t)at;
            dma_queue_add_bytes(DMA_VRAM, t->tiles, g_rom + ROM_PIECE_FRAMES, PIECE_FRAME_BYTES / 2);
        }
        sprite_entry_append((uint16_t)(y + 0x70), SIZE_2x2, (uint16_t)((t->tiles >> 5) | gs.hud_palette), (uint16_t)(x + 0x70));
    }
    if (!on_screen) {
        if (t->has_tiles) { vram_block_free(t->tiles); t->has_tiles = 0; t->frame = 4; }   /* ROM 0x35298 */
        return;
    }
    if (--t->delay >= 0) return;
    t->delay = PIECE_DELAY;
    if (++t->frame >= PIECE_FRAME_COUNT) t->frame = 0;
    if (t->has_tiles) dma_queue_add_bytes(DMA_VRAM, t->tiles, g_rom + ROM_PIECE_FRAMES + (uint32_t)rom8(ROM_PIECE_FRAME_ORDER + t->frame) * PIECE_FRAME_BYTES, PIECE_FRAME_BYTES / 2);
}

/* ROM 0x34E54 */
void level_collection_piece_start(void) {
    uint32_t list = rom32(ROM_PIECE_LISTS + gs.level_number * 4u); PieceTask *t;
    if (!list) return;
    t = (PieceTask *)frame_task_register(sizeof *t, PRIORITY, piece_task);
    if (t) { t->list = list; t->frame = 4; }
}

typedef struct MeekoItemTask { FrameTask base; uint32_t list; uint16_t tiles; } MeekoItemTask;

/* ROM 0x5F130: draws the items ({x, y, ?} records ended by a negative word) and lets Meeko take them (positions without the anchor) */
static void meeko_item_task(FrameTask *task) {
    MeekoItemTask *t = (MeekoItemTask *)task; uint32_t rec; unsigned n = 0;
    int16_t mx, my;
    if (gs.engine_paused || !gs.meeko_actor) return;
    mx = (int16_t)(gs.meeko_actor->x >> 16); my = (int16_t)(gs.meeko_actor->y >> 16);
    for (rec = t->list; rec && !(rom16(rec) & 0x8000); rec += 6, n++) {
        int16_t ix = (int16_t)rom16(rec), iy = (int16_t)rom16(rec + 2), x, y;
        if (gs.meeko_items_taken & (1u << (n & 31))) continue;
        x = (int16_t)(ix - gs.camera_x); if (x < 0 || x > 0x148) continue;
        y = (int16_t)(iy - gs.camera_y); if (y < 0 || y > 0xF0) continue;
        sprite_entry_append((uint16_t)(y + 0x70), SIZE_2x2, (uint16_t)((t->tiles >> 5) | gs.hud_palette), (uint16_t)(x + 0x78));
        if ((int16_t)(mx - MEEKO_ITEM_REACH) > ix || (int16_t)(mx + MEEKO_ITEM_REACH) < ix) continue;
        if ((int16_t)(my - MEEKO_ITEM_REACH) > iy || (int16_t)(my + MEEKO_ITEM_REACH) < iy) continue;
        gs.meeko_items_count++;
        gs.meeko_items_taken |= 1u << (n & 31);
        sparkle(ix, iy, SOUND_MEEKO_ITEM);
    }
}

/* ROM 0x5EFE0 */
void meeko_items_start(uint32_t list) {
    MeekoItemTask *t; int32_t at;
    gs.meeko_items_count = 0; gs.meeko_items_taken = 0;
    at = vram_block_alloc(MEEKO_ITEM_BYTES);
    if (at == VRAM_NONE) return;
    dma_queue_add_bytes(DMA_VRAM, (uint16_t)at, g_rom + ROM_MEEKO_ITEM_TILES, MEEKO_ITEM_BYTES / 2);
    t = (MeekoItemTask *)frame_task_register(sizeof *t, PRIORITY, meeko_item_task);
    if (t) { t->list = list; t->tiles = (uint16_t)at; }
}
