/* Blown leaves. A group is one frame task with its particles; all groups share three sets of leaf tiles (one per colour), loaded by the first
 * group and freed by the last (reference count at RAM -0x6C7A). */
#include "gfx/leaf_particles.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    ROM_LEAF_SETS = 0x43F48,       /* three tables of five "BODY" chunks (0x43F48, 0x43F5C, 0x43F70) */
    ROM_WOBBLE = 0x43F84,          /* signed offsets; the vertical one is read 0x40 entries further */
    LEAF_SETS = 3, LEAF_PIECES = 5, LEAF_PALETTE_SLOT = 1, TILE_BYTES = 32,
    BURST_LEAVES = 20, GUST_LEAVES = 5, PRIORITY = 0x8000, SPIN_FRAMES = 0x20, DEAD = 0xFFFF, SOUND_LEAVES_GONE = 0x52
};

typedef struct Leaf {
    uint8_t  kind, spin;           /* tile variant and its animation counter */
    uint16_t tiles;                /* VRAM address of the colour's tiles, DEAD once gone */
    uint16_t speed, phase;         /* phase += speed; its high byte indexes the wobble table */
    int16_t  x, y;                 /* world position */
} Leaf;
typedef struct LeafTask { FrameTask base; unsigned count; Leaf leaves[BURST_LEAVES]; } LeafTask;

/* ROM 0x43BBC: loads the three colour sets for the first group */
static void tiles_acquire(void) {
    unsigned set, i;
    if (!gs.leaf_groups) {
        for (set = 0; set < LEAF_SETS; set++) {
            uint32_t table = ROM_LEAF_SETS + set * LEAF_PIECES * 4, bytes = 0; int32_t at; uint16_t dest;
            for (i = 0; i < LEAF_PIECES; i++) bytes += rom32(rom32(table + i * 4) + 4);
            at = vram_block_alloc((uint16_t)bytes);
            gs.leaf_tiles[set] = dest = (uint16_t)at;
            if (at == VRAM_NONE) continue;
            for (i = 0; i < LEAF_PIECES; i++) {
                uint32_t chunk = rom32(table + i * 4), size = rom32(chunk + 4);
                dma_queue_add_bytes(DMA_VRAM, dest, g_rom + chunk + 8, (uint16_t)(size / 2));
                dest = (uint16_t)(dest + size);
            }
        }
        palette_set_acquire(LEAF_PALETTE_SLOT, 0);
    }
    gs.leaf_groups++;
}

/* ROM 0x43F08 */
static void tiles_release(void) {
    unsigned set;
    if (--gs.leaf_groups) return;
    for (set = 0; set < LEAF_SETS; set++) if (gs.leaf_tiles[set] != DEAD) vram_block_free(gs.leaf_tiles[set]);
}

/* ROM 0x43712: moves the leaves to the right and draws them; the group ends when all are gone */
static void leaf_task(FrameTask *task) {
    LeafTask *t = (LeafTask *)task; unsigned i, alive = 0;
    if (gs.engine_paused) return;
    for (i = 0; i < t->count; i++) {
        Leaf *l = &t->leaves[i]; uint16_t attr; int16_t x, y; uint8_t wobble;
        if (++l->spin == SPIN_FRAMES) { l->kind = (uint8_t)random_below(LEAF_PIECES); l->spin = 0; }
        attr = (uint16_t)((int8_t)l->kind * 8 + (l->spin >> 2));
        if (l->tiles == DEAD) continue;
        alive++;
        attr = (uint16_t)(attr + (l->tiles >> 5));
        l->phase = (uint16_t)(l->phase + l->speed);
        wobble = (uint8_t)(l->phase >> 8);
        l->x = (int16_t)(l->x + 2);
        x = (int16_t)((int8_t)rom8(ROM_WOBBLE + wobble) + l->x);
        y = (int16_t)((int8_t)rom8(ROM_WOBBLE + 0x40 + wobble) + l->y);
        if ((uint16_t)y > gs.water_line) l->tiles = DEAD;
        x = (int16_t)(x - gs.camera_x);
        if (x < 0) continue;
        if (x >= 0x140) l->tiles = DEAD;
        y = (int16_t)(y - gs.camera_y);
        sprite_entry_append((uint16_t)(y + 0x80), 0, (uint16_t)(attr | gs.hud_palette), (uint16_t)(x + 0x80));
    }
    if (alive) return;
    tiles_release();
    frame_task_unregister(task);
    audio_sound_stop(SOUND_LEAVES_GONE);
}

/* a new leaf group holding a reference to the tiles */
/* ROM 0x43802 (unreached: no code registers it): the mirror of the task above, drifting to the left */
void leaf_task_leftward(FrameTask *task) {
    LeafTask *t = (LeafTask *)task; unsigned i, alive = 0;
    if (gs.engine_paused) return;
    for (i = 0; i < t->count; i++) {
        Leaf *l = &t->leaves[i]; uint16_t attr, line; int16_t x, y; uint8_t wobble;
        if (++l->spin == SPIN_FRAMES) { l->kind = (uint8_t)random_below(LEAF_PIECES); l->spin = 0; }
        attr = (uint16_t)((int8_t)l->kind * 8 + (l->spin >> 2));
        if (l->tiles == DEAD) continue;
        alive++;
        attr = (uint16_t)(attr + (l->tiles >> 5));
        l->phase = (uint16_t)(l->phase + l->speed);
        wobble = (uint8_t)(l->phase >> 8);
        l->x = (int16_t)(l->x - 2);
        x = (int16_t)((int8_t)rom8(ROM_WOBBLE + wobble) + l->x);
        y = (int16_t)((int8_t)rom8(ROM_WOBBLE + 0x40 + wobble) + l->y);
        if ((uint16_t)y > gs.water_line) l->tiles = DEAD;
        x = (int16_t)(x - gs.camera_x);
        if (x <= 0) l->tiles = DEAD;
        if (x >= 0x140) continue;
        y = (int16_t)(y - gs.camera_y);
        if ((int16_t)gs.hud_palette >= 0) gs.leaf_last_line = gs.hud_palette;            /* -0x6C7C: keeps the line while none is set */
        line = gs.leaf_last_line;
        sprite_entry_append((uint16_t)(y + 0x80), 0, (uint16_t)(attr | line), (uint16_t)(x + 0x80));
    }
    if (alive) return;
    tiles_release();
    frame_task_unregister(task);
    audio_sound_stop(SOUND_LEAVES_GONE);
}

static LeafTask *group_new(unsigned count) {
    LeafTask *t;
    tiles_acquire();
    t = (LeafTask *)frame_task_register(sizeof *t, PRIORITY, leaf_task);
    if (t) t->count = count;
    return t;
}

/* ROM 0x43520 */
void leaf_burst_spawn(void) {
    LeafTask *t = group_new(BURST_LEAVES); unsigned i;
    int16_t left = (int16_t)(gs.camera_x - 0xA4), top = (int16_t)(gs.camera_y + 0x50);
    if (!t) return;
    for (i = 0; i < t->count; i++) {
        Leaf *l = &t->leaves[i]; uint16_t r;
        l->tiles = gs.leaf_tiles[random_below(LEAF_SETS)];
        l->speed = (uint16_t)(random_below(10) + 0x100);
        r = random_below(100);
        l->phase = (uint16_t)((uint16_t)(r << 9) - 0x6400);
        l->y = (int16_t)(random_below(0x20) + top);
        l->x = (int16_t)(r + left);
    }
}

/* ROM 0x435C6 */
void leaf_gust_spawn(void) {
    LeafTask *t = group_new(GUST_LEAVES); unsigned i;
    int16_t left = (int16_t)(gs.camera_x - 0x108), top = (int16_t)(gs.camera_y + 0x50);
    if (!t) return;
    for (i = 0; i < t->count; i++) {
        Leaf *l = &t->leaves[i];
        l->tiles = gs.leaf_tiles[random_below(LEAF_SETS)];
        l->speed = (uint16_t)(random_below(0x1E) + 0xF1);
        l->phase = (uint16_t)(random_below(0x96) << 8);
        l->x = (int16_t)(random_below(0xC8) + left);
        l->y = (int16_t)(random_below(0x64) + top);
    }
}

/* forgets the tile references when a level starts */
/* ROM 0x4366C (unreached): a gust from the right edge of the screen (still driven by the rightward task, as in the ROM) */
void leaf_gust_from_right_spawn(void) {
    LeafTask *t = group_new(GUST_LEAVES); unsigned i;
    int16_t left = (int16_t)(gs.camera_x + 0x140), top = (int16_t)(gs.camera_y + 0x50);
    if (!t) return;
    for (i = 0; i < t->count; i++) {
        Leaf *l = &t->leaves[i];
        l->tiles = gs.leaf_tiles[random_below(LEAF_SETS)];
        l->speed = (uint16_t)(random_below(0x1E) + 0xF1);
        l->phase = (uint16_t)(random_below(0x96) << 8);
        l->x = (int16_t)(random_below(0xC8) + left);
        l->y = (int16_t)(random_below(0x64) + top);
    }
}

void leaf_particles_reset(void) { gs.leaf_groups = 0; }
