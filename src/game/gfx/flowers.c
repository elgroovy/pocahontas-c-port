/* Flowers and butterflies. The flower data at 0x52814: flower count, pointer to the flower groups, last camera x with flowers, then one pointer
 * to a group per 64 pixel camera column (six columns are on screen). A group is {state index * 4, count - 1, (x, y, colour) each}; a negative
 * colour is picked at random. Every frame the open flowers on screen are listed; the butterflies fly from one of them to another. */
#include "gfx/flowers.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "assets/form.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "player/player.h"
#include "game.h"

enum {
    ROM_FLOWERS = 0x52814, ROM_BUTTERFLY_TILES = 0x7556, ROM_SINE = 0xBD0AE,
    FLOWER_MAX = 99, FLOWER_COLOURS = 4, FLOWER_BYTES = 0x60, FLOWER_FRAMES = 3, FLOWER_OPEN = 2, OPEN_MAX = 64, PALETTE_SLOT = 1,
    FLOWER_PRIORITY = 0x8000, FLOWER_LAYER = 0xA, COLUMNS_ON_SCREEN = 6, FIRST_TOUCH_DELAY = 10, STEP_DELAY = 5,
    BUTTERFLY_MAX = 4, BUTTERFLY_PRIORITY = 0x8000, BUTTERFLY_LAYER = 0xB, BUTTERFLY_SPAWN_CHANCE = 0xC8,
    STATE_FLAP = 1, STATE_PERCHED = 2, STATE_LIFTING = 4, STATE_HOVERING = 8
};

typedef struct Flower { uint8_t phase; int8_t delay; uint16_t tile; } Flower;
typedef struct FlowerTask { FrameTask base; uint16_t tiles; Flower flowers[FLOWER_MAX]; } FlowerTask;
typedef struct Butterfly {
    int32_t x, y, vx, vy;          /* world position and velocity, 16.16 */
    uint16_t angle_x, angle_y, timer;
    uint8_t state, bit;
} Butterfly;
typedef struct ButterflyTask { FrameTask base; uint16_t tiles, count, used; Butterfly list[BUTTERFLY_MAX]; } ButterflyTask;

/* the open flowers on screen this frame (RAM -0x6C58, count -0x6C5A) */
static Point16  open_flowers[OPEN_MAX];
static uint16_t open_count;

/* the open flowers for the insects */
const Point16 *flowers_open_list(unsigned *count) { *count = open_count; return open_flowers; }

/* ROM 0x52760: one column's group of flowers */
static void draw_group(FlowerTask *t, uint32_t group, int16_t near_x, int16_t near_y) {
    unsigned first = rom16(group) / 4u, count = rom16(group + 2) + 1u, i;
    uint32_t p = group + 4;
    for (i = 0; i < count && first + i < FLOWER_MAX; i++, p += 6) {
        Flower *f = &t->flowers[first + i];
        int16_t x, y;
        y = (int16_t)(rom16(p + 2) - gs.camera_y);
        if (y < 0 || y > 0xE0) continue;
        x = (int16_t)(rom16(p) - gs.camera_x);
        if (x < 0) continue;
        if (f->phase == FLOWER_OPEN) {
            if (open_count < OPEN_MAX) { open_flowers[open_count].x = x; open_flowers[open_count].y = y; open_count++; }
        } else {
            int touched = f->delay >= 0;
            if (!touched) {
                int16_t dx = (int16_t)(rom16(p) - near_x), dy = (int16_t)(rom16(p + 2) - near_y);
                if (dx >= 0 && dx <= 0xA && dy >= 0 && dy <= 0x50) { f->delay = FIRST_TOUCH_DELAY; touched = 1; }
            }
            if (touched && --f->delay == 0) { f->delay = STEP_DELAY; f->phase++; }
        }
        sprite_entry_append((uint16_t)(y + 0x80), 0, (uint16_t)((uint16_t)(f->tile + f->phase + (t->tiles >> 5)) | gs.hud_palette), (uint16_t)(x + 0x80));
    }
}

/* ROM 0x526B2 */
static void flower_task(FrameTask *task) {
    FlowerTask *t = (FlowerTask *)task;
    uint32_t columns = ROM_FLOWERS + 8;
    int16_t cx = gs.camera_x, near_x, near_y; unsigned i;
    open_count = 0;
    sprite_layer_begin(FLOWER_LAYER);
    if (cx < 0 || cx > (int16_t)rom16(ROM_FLOWERS + 6) || !player.object) return;
    near_x = (int16_t)((int16_t)(player.object->x >> 16) + player.object->anchor->x - 5);
    near_y = (int16_t)((int16_t)(player.object->y >> 16) + player.object->anchor->y - 0x28);
    columns += (uint32_t)(((uint16_t)cx >> 4) & 0xFFFC);
    for (i = 0; i < COLUMNS_ON_SCREEN; i++) {
        uint32_t group = rom32(columns + i * 4);
        if (group) draw_group(t, group, near_x, near_y);
    }
}

/* ROM 0x525EE */
void level1_flowers_start(void) {
    /* tiles of the four colours, in colour order */
    static const uint32_t chunks[FLOWER_COLOURS] = { 0x3DED38, 0x3DEDA0, 0x3DEE08, 0x3DEE70 };
    static const uint16_t random_colour[3] = { 0, 2, 3 };                                   /* ROM 0x526AC */
    FlowerTask *t; uint32_t p = rom32(ROM_FLOWERS + 2); unsigned count = rom16(ROM_FLOWERS), i, left = 0; int32_t at;
    at = vram_block_alloc(FLOWER_COLOURS * FLOWER_BYTES);
    if (at == VRAM_NONE) return;
    t = (FlowerTask *)frame_task_register(sizeof *t, FLOWER_PRIORITY, flower_task);
    if (!t) return;
    t->tiles = (uint16_t)at;
    for (i = 0; i < FLOWER_COLOURS; i++) dma_queue_add_bytes(DMA_VRAM, (uint16_t)(at + (int32_t)(i * FLOWER_BYTES)), g_rom + chunks[i] + 8, FLOWER_BYTES / 2);
    for (i = 0; i < count && i < FLOWER_MAX; i++, p += 6) {
        uint16_t colour;
        if (!left) { left = rom16(p + 2) + 1u; p += 4; }
        left--;
        colour = rom16(p + 4);
        if (colour & 0x8000) colour = random_colour[random_below(3)];
        t->flowers[i].tile = (uint16_t)(colour * FLOWER_FRAMES);
        t->flowers[i].phase = 0;
        t->flowers[i].delay = -1;
    }
    open_count = 0;
    palette_set_acquire(PALETTE_SLOT, 0);
}

/* ROM 0x47B4..0x485A: flies towards an open flower (or, now and then, off the screen) */
static void choose_target(Butterfly *b) {
    Point16 target = { 0, 0 };
    uint16_t r = random_below((uint16_t)(open_count + 2));
    int32_t speed, time, other; int16_t dx, dy, major, minor; int swapped;
    if ((int16_t)r <= (int16_t)open_count) {
        if (r < open_count) target = open_flowers[r];
        else { target.x = -1; target.y = -1; }                                              /* the list's terminator */
    }
    speed = (uint16_t)(random_below(0x100) + 0x80);
    dx = (int16_t)(target.x + gs.camera_x - (int16_t)(b->x >> 16));
    dy = (int16_t)(target.y + gs.camera_y - 4 - (int16_t)(b->y >> 16));
    swapped = !(dy <= dx);                                                                  /* a signed comparison in the original */
    major = swapped ? dy : dx; minor = swapped ? dx : dy;
    if (major) {
        if (major < 0) speed = -speed;
        time = (int16_t)(((int32_t)major * 256) / speed);
        if (time) {
            other = (int16_t)(((int32_t)minor * (int16_t)speed) / major);
            speed *= 256; other *= 256;
            b->timer = (uint16_t)time;
            b->vx = swapped ? other : speed;
            b->vy = swapped ? speed : other;
            b->state &= STATE_FLAP;
            return;
        }
    }
    b->state = 3; b->timer = 0x32;
}

/* ROM 0x4676..0x47B2: one butterfly */
static void butterfly_update(ButterflyTask *t, Butterfly *b) {
    int16_t wobble_x = 0, wobble_y = 0, x, y; uint16_t tile;
    int wobbling = 0;
    b->angle_x = (uint16_t)(b->angle_x + 0x3A);
    b->angle_y = (uint16_t)(b->angle_y + 0x33);
    if (b->state & STATE_PERCHED) {
        if (--b->timer == 0) { b->vx = 0; b->vy = (int32_t)0xFFFF8000; b->timer = 0x14; b->state = STATE_LIFTING; wobbling = 1; }
    } else if (b->state & STATE_HOVERING) {
        wobbling = 1;
        if (--b->timer == 0) { choose_target(b); }
    } else if (b->state & STATE_LIFTING) {
        wobbling = 1;
        b->y += b->vy;
        if (--b->timer == 0) { b->state = STATE_HOVERING; b->timer = 0x32; }
    } else {
        b->x += b->vx; b->y += b->vy;
        if (--b->timer != 0) wobbling = 1;
        else { b->state |= STATE_PERCHED; b->timer = 0x64; }
    }
    if (wobbling) {
        b->state ^= STATE_FLAP;
        wobble_y = (int16_t)((int16_t)rom16(ROM_SINE + (b->angle_x & 0x7FE)) >> 13);
        wobble_x = (int16_t)((int16_t)rom16(ROM_SINE + (b->angle_y & 0x7FE)) >> 13);
    }
    tile = (uint16_t)((t->tiles >> 5) + gs.hud_palette + (b->state & STATE_FLAP));
    x = (int16_t)((int16_t)(b->x >> 16) + wobble_x - gs.camera_x);
    y = (int16_t)((int16_t)(b->y >> 16) + wobble_y - gs.camera_y);
    if (x < 0 || y < 0 || x >= 0x148 || y >= 0xE0) { t->count--; t->used &= (uint16_t)~b->bit; return; }
    if (b->vx < 0) tile ^= 0x800;
    sprite_entry_append((uint16_t)(y + 0x80), 0, tile, (uint16_t)(x + 0x80));
}

/* ROM 0x45F0: a new butterfly at a side of the screen */
static void butterfly_spawn(ButterflyTask *t) {
    unsigned i; Butterfly *b; uint16_t side;
    for (i = 0; i < BUTTERFLY_MAX && (t->used & (1u << i)); i++) { }
    if (i == BUTTERFLY_MAX) return;
    b = &t->list[i];
    side = random_below(2);
    if (side) side = 0x130;
    b->x = (int32_t)(((uint32_t)(uint16_t)(side + 8 + gs.camera_x) << 16) | ((uint32_t)b->x & 0xFFFF));
    b->y = (int32_t)(((uint32_t)(uint16_t)(gs.camera_y + 0x70) << 16) | ((uint32_t)b->y & 0xFFFF));
    b->state = STATE_HOVERING; b->timer = 0x32; b->bit = (uint8_t)(1u << i);
    t->used |= b->bit; t->count++;
    b->angle_x = random_below(0x800);
    b->angle_y = random_below(0x800);
}

/* ROM 0x459E */
static void butterfly_task(FrameTask *task) {
    ButterflyTask *t = (ButterflyTask *)task; unsigned i; uint16_t mask;
    if (gs.engine_paused) return;
    if (t->count < BUTTERFLY_MAX && t->count < open_count && random_below(BUTTERFLY_SPAWN_CHANCE) == 1) butterfly_spawn(t);
    sprite_layer_begin(BUTTERFLY_LAYER);
    mask = t->used;
    for (i = 0; i < BUTTERFLY_MAX; i++, mask >>= 1) if (mask & 1) butterfly_update(t, &t->list[i]);
}

/* ROM 0x4572 */
void level1_butterflies_start(void) {
    ButterflyTask *t = (ButterflyTask *)frame_task_register(sizeof *t, BUTTERFLY_PRIORITY, butterfly_task);
    if (t) t->tiles = form_body_load(g_rom + ROM_BUTTERFLY_TILES);
}
