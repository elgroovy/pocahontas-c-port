/* Flying groups. Each record {x0, y, x1, member count, palette slot}, the list ends with a negative word. A group cruises from x0 to x1 and back,
 * pausing to turn: during the turn the members cross the end one after the other, each showing the turning frames. All groups share one set of
 * tiles, loaded while at least one of them is on screen. */
#include "gfx/flocks.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "game.h"

enum {
    ROM_FLOCK_LISTS = 0x54A74, ROM_EMPTY_LIST = 0x55174, ROM_TILE_BYTES = 0x270DC4, ROM_TILES = 0x270DC6, TILE_WORDS = 0xC0, ROM_SINE = 0xBD0AE,
    ROM_TURN_RIGHT = 0x54C38, ROM_TURN_LEFT = 0x54D34, ROM_FLAP = 0x54CF0,          /* (frame, x offset) pairs and the four wing frames */
    PRIORITY = 0x8000, RECORD_SIZE = 0xA, MEMBER_MAX = 16, TURN_FRAMES = 0x76, TURN_SPAN = 0x64, TURN_WINDOW = 0x12,
    FLAP_DELAY = 5, ANGLE_STEP = 0x28, SIZE_2x1 = 0x04, HFLIP = 0x800, NONE = 0xFFFF
};

typedef struct Member { uint16_t x, y; int8_t delay; uint8_t frame; uint16_t angle; } Member;
typedef struct FlockTask {
    FrameTask base;
    uint16_t x0, x1, count, slot, x, y, timer;
    uint8_t  backwards;            /* flying from x1 to x0 */
    uint16_t line, tiles;          /* palette line and tile address while on screen, NONE otherwise */
    Member   members[MEMBER_MAX];
} FlockTask;

/* ROM 0x54F4A: palette and (for the first group on screen) the tiles */
static void acquire(FlockTask *f) {
    if (!gs.flock_users) {
        int32_t at = vram_block_alloc(rom16(ROM_TILE_BYTES));
        if (at == VRAM_NONE) return;
        gs.flock_users = 1;
        gs.flock_tiles = f->tiles = (uint16_t)at;
        dma_queue_add_bytes(DMA_VRAM, f->tiles, g_rom + ROM_TILES, TILE_WORDS);
    } else {
        gs.flock_users++;
        f->tiles = gs.flock_tiles;
    }
    f->line = palette_set_acquire(f->slot, 0);
}

/* ROM 0x550AA */
static void release(FlockTask *f) {
    if (f->tiles != NONE) {
        f->tiles = NONE;
        if (--gs.flock_users == 0) vram_block_free(gs.flock_tiles);
    }
    if (f->line != NONE) { palette_set_release(f->slot); f->line = NONE; }
}

/* advances the wing animation and returns the frame */
static uint8_t next_flap(Member *m) {
    if (--m->delay < 0) { m->delay = FLAP_DELAY; if (++m->frame >= 4) m->frame = 0; }
    return rom8(ROM_FLAP + m->frame);
}

/* ROM 0x54B40 */
static void flock_task(FrameTask *task) {
    FlockTask *f = (FlockTask *)task;
    int16_t sx, sy; uint16_t base, elapsed, i;
    if (gs.engine_paused) return;
    if (f->timer) { if (--f->timer == 0) f->backwards = (uint8_t)~f->backwards; }
    else if (!(f->backwards & 0x80)) { if (++f->x >= f->x1) f->timer = TURN_FRAMES; }
    else { if (--f->x <= f->x0) f->timer = TURN_FRAMES; }
    sx = (int16_t)(f->x - gs.camera_x); sy = (int16_t)(f->y - gs.camera_y);
    if (sx < -100 || sx > 0x140 || sy < -0x28 || sy > 0xE0) { if (f->line != NONE || f->tiles != NONE) release(f); return; }
    if (f->tiles == NONE) { acquire(f); if (f->tiles == NONE) { if (f->line != NONE) release(f); return; } }
    if (f->line == NONE) { release(f); return; }
    base = (uint16_t)((f->tiles >> 5) + f->line);
    elapsed = (uint16_t)(TURN_FRAMES - f->timer);
    for (i = 0; i < f->count && i < MEMBER_MAX; i++) {
        Member *m = &f->members[i];
        uint16_t attr = 0, x, y;
        if (!f->timer) {                                    /* cruising */
            if (!f->backwards) x = (uint16_t)(f->x + m->x);
            else { attr = HFLIP; x = (uint16_t)(TURN_SPAN - m->x + f->x); }
            attr |= next_flap(m);
        } else if (!f->backwards) {                         /* turning at the right end */
            uint16_t end = f->x1, far_end = (uint16_t)(end + TURN_SPAN), at = (uint16_t)(m->x + end + elapsed);
            if (at < far_end) { x = at; attr = next_flap(m); }
            else if ((uint16_t)(at - far_end) <= TURN_WINDOW) {
                uint32_t r = ROM_TURN_RIGHT + 2u * (uint16_t)(at - far_end);
                attr = rom8(r); x = (uint16_t)((int8_t)rom8(r + 1) + far_end);
            } else {
                x = (uint16_t)(far_end - (uint16_t)(at - far_end - TURN_WINDOW));
                attr = (uint16_t)(HFLIP | next_flap(m));
            }
        } else {                                            /* turning at the left end */
            uint16_t end = f->x0, at = (uint16_t)(TURN_SPAN - m->x + (uint16_t)(end - elapsed));
            if (at > end) { x = at; attr = (uint16_t)(HFLIP | next_flap(m)); }
            else if ((uint16_t)(end - at) <= TURN_WINDOW) {
                uint32_t r = ROM_TURN_LEFT + 2u * (uint16_t)(end - at);
                attr = (uint16_t)(HFLIP | rom8(r)); x = (uint16_t)((int8_t)rom8(r + 1) + end);
            } else {
                x = (uint16_t)((uint16_t)(end - at - TURN_WINDOW) + end);
                attr = next_flap(m);
            }
        }
        x = (uint16_t)(x - gs.camera_x + 0x80);
        y = (uint16_t)(f->y + m->y - gs.camera_y + 0x80 + ((int16_t)rom16(ROM_SINE + (m->angle & 0x7FE)) >> 14));
        sprite_entry_append(y, SIZE_2x1, (uint16_t)(attr + base), x);
        m->angle = (uint16_t)(m->angle + ANGLE_STEP);
    }
}

/* ROM 0x54A90 */
void level_flocks_start(void) {
    uint32_t p = rom32(ROM_FLOCK_LISTS + gs.level_number * 4u);
    gs.flock_users = 0; gs.flock_tiles = NONE;
    if (p == ROM_EMPTY_LIST) return;
    for (; !(rom16(p) & 0x8000); p += RECORD_SIZE) {
        FlockTask *f = (FlockTask *)frame_task_register(sizeof *f, PRIORITY, flock_task);
        unsigned i;
        if (!f) return;
        f->x0 = f->x = rom16(p); f->y = rom16(p + 2); f->x1 = rom16(p + 4); f->count = rom16(p + 6); f->slot = rom16(p + 8);
        f->line = f->tiles = NONE;
        for (i = 0; i < f->count && i < MEMBER_MAX; i++) {
            Member *m = &f->members[i];
            m->angle = random_below(0x800);
            m->x = random_below(0x64);
            m->y = random_below(0x28);
            m->frame = 0;
            m->delay = (int8_t)(f->count - 1 - i);          /* the flaps start out of step */
        }
    }
}
