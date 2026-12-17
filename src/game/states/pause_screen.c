/* The pause screen. When a pause is requested (Start, or a helper granting an ability) the game freezes and nine ability icons spin into a ring:
 * the ones Pocahontas has grow out from the centre, the others come in from outside. The glide icon carries one pip per glide charge. After a
 * helper the new icon pulses for three seconds, then its message is shown; otherwise Start closes the screen. */
#include "states/pause_screen.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "core/frame_task.h"
#include "input/pad.h"
#include "player/player.h"
#include "level/level_hints.h"
#include "text/text.h"
#include "game.h"

enum {
    ROM_ICONS = 0x4D4E, ICON_LIT_OFFSET = 0x1200, ICON_BYTES = 0x200, ICONS = 9, ROM_PIP_FRAMES = 0x75A6, PIP_BYTES = 0x20, PIP_FRAMES = 6,
    ROM_MESSAGES = 0x3C9C, ROM_SINE = 0xBD0AE, PRIORITY = 0x10, HIGHLIGHT_PRIORITY = 0x8000, HIGHLIGHT_FRAMES = 0x90,
    ANGLE_STEP = 0xE2, FIRST_TURN = 0x154, TURN_STEP = 8, RING = 0x43, RING_REACHED = 0x40, RING_TARGET = 0x46, OUTER = 0xC8, CLOSED = 0xA,
    CENTRE_X = 0x110, CENTRE_Y = 0xE0, SIZE_4x4 = 0x0F, GLIDE_HELPER = 7, NONE = 0xFFFF, NO_HELPER = 0xFF
};

typedef enum { PAUSE_WAITING, PAUSE_PLAIN, PAUSE_OPENING, PAUSE_OPEN, PAUSE_CLOSING } PauseState;
typedef struct PauseTask {
    FrameTask base;
    PauseState state;
    uint16_t abilities;            /* player flags << 7: bit 15 belongs to the first icon */
    uint16_t radius_inner, radius_outer;
    int16_t  turn;
    uint8_t  pip_delay, pip_frame, seconds, ticks;
    uint16_t icons[ICONS], pip;
} PauseTask;

typedef struct HighlightTask { FrameTask base; uint32_t source; uint16_t tiles; uint8_t pixels[ICON_BYTES]; } HighlightTask;

/* ROM 0x4336: pulses the colours of the helper's icon */
static void highlight_task(FrameTask *task) {
    HighlightTask *h = (HighlightTask *)task; unsigned i, step, high, low;
    if (!task->timer) { frame_task_unregister(task); return; }
    step = (task->timer / 3u) % 16u;
    if (step >= 8) step = 16 - step;
    if (step >= 6) step = 4;
    step += 2;
    high = step + 1 < 0xA ? step + 1 : 0xA;
    low = step >> 1; high = (high << 3) & 0xF0;
    for (i = 0; i < ICON_BYTES; i++) {
        uint8_t b = rom8(h->source + i), lo = b & 0x0F, hi = b & 0xF0, out = 0;
        if (b) {
            out = (uint8_t)(lo == 0 ? 0 : lo == 1 ? low : 0x0D);
            out |= (uint8_t)(hi == 0 ? 0 : hi == 0x10 ? high : 0xD0);
        }
        h->pixels[i] = out;
    }
    dma_queue_add_bytes(DMA_VRAM, h->tiles, h->pixels, ICON_BYTES / 2);
}

/* ROM 0x4314 */
static void highlight_start(uint32_t source, uint16_t tiles) {
    HighlightTask *h = (HighlightTask *)frame_task_register(sizeof *h, HIGHLIGHT_PRIORITY, highlight_task);
    if (h) { h->base.timer = HIGHLIGHT_FRAMES; h->source = source; h->tiles = tiles; }
}

/* ROM 0x39D8..0x3BBE: freezes the game and loads the icons */
static void open_screen(PauseTask *p) {
    unsigned i; uint16_t flags; int32_t at;
    p->abilities = (uint16_t)(gs.player_flags << 7);
    sprite_table_snapshot();
    gs.engine_paused = 0xFF;
    if (gs.pause_requested != 1) { p->state = PAUSE_PLAIN; return; }
    if (player.helper_kind != NO_HELPER) { p->seconds = 5; p->ticks = 0xF; }
    p->radius_inner = 0; p->radius_outer = OUTER; p->turn = FIRST_TURN; p->pip_delay = 1; p->pip_frame = 0;
    for (i = 0; i < ICONS; i++) p->icons[i] = NONE;
    p->pip = NONE;
    flags = p->abilities;
    for (i = 0; i < ICONS; i++, flags = (uint16_t)(flags << 1)) {
        unsigned bit = ICONS - 1 - i;
        uint32_t source = ROM_ICONS + i * ICON_BYTES + ((flags & 0x8000) ? ICON_LIT_OFFSET : 0);
        at = vram_block_alloc(ICON_BYTES);
        p->icons[i] = (uint16_t)at;
        if (at == VRAM_NONE) break;
        if (bit == player.helper_kind) highlight_start(source, p->icons[i]);
        dma_queue_add_bytes(DMA_VRAM, p->icons[i], g_rom + source, ICON_BYTES / 2);
    }
    at = vram_block_alloc(PIP_BYTES);
    p->pip = (uint16_t)at;
    palette_set_acquire(1, 0);
    p->state = PAUSE_OPENING;
}

/* ROM 0x39AA: lets the game run again */
static void unpause(PauseTask *p) {
    gs.snapshot_pending = 1;
    gs.engine_paused = 0;
    gs.pause_requested = 0;
    p->state = PAUSE_WAITING;
}

/* ROM 0x40D0..0x4312: the ring */
static void draw_ring(PauseTask *p, uint16_t inner, uint16_t outer) {
    unsigned i; uint16_t angle = (uint16_t)-p->turn, flags = p->abilities; int16_t glide_x = 0, glide_y = 0;
    if (--p->pip_delay == 0) {
        if (++p->pip_frame >= PIP_FRAMES) p->pip_frame = 0;
        p->pip_delay = PIP_FRAMES;
        if (p->pip != NONE) dma_queue_add_bytes(DMA_VRAM, p->pip, g_rom + ROM_PIP_FRAMES + (uint32_t)p->pip_frame * PIP_BYTES, PIP_BYTES / 2);
    }
    for (i = 0; i < ICONS; i++, flags = (uint16_t)(flags << 1)) {
        int16_t radius = (int16_t)((flags & 0x8000) ? inner : outer), x, y;
        uint16_t a = angle & 0x7FE;
        x = (int16_t)(((int32_t)(int16_t)rom16(ROM_SINE + a) * radius) >> 15);
        y = (int16_t)-(int16_t)rom16(ROM_SINE + ((a + 0x200) & 0x7FE));
        y = (int16_t)(((int32_t)y * radius) >> 15);
        x = (int16_t)(x + CENTRE_X); y = (int16_t)(y + CENTRE_Y);
        angle = (uint16_t)(a + ANGLE_STEP);
        if (i == 1) { glide_x = x; glide_y = y; }
        if (p->icons[i] != NONE) sprite_entry_append((uint16_t)y, SIZE_4x4, (uint16_t)(0x8000 | gs.hud_palette | (p->icons[i] >> 5)), (uint16_t)x);
    }
    if (p->pip == NONE) return;
    for (i = 0; i < gs.glide_charges; i++)
        sprite_entry_append((uint16_t)(glide_y + 0x1E), 0, (uint16_t)(0x8000 | gs.hud_palette | (p->pip >> 5)), (uint16_t)(glide_x + 8 * i));
}

/* ROM 0x3C38..0x3CF6: after a helper the screen closes by itself, otherwise on Start */
static int close_requested(PauseTask *p) {
    if (player.helper_kind == NO_HELPER) return (pad[0].pressed & PAD_START) != 0;
    if (--p->ticks != 0xF1) return 0;
    if ((int8_t)--p->seconds >= 0) { p->ticks = 0xF; return 0; }
    if (!(player.helper_kind & 0x80)) {
        uint32_t message;
        if (player.helper_kind == GLIDE_HELPER) { gs.hints[HINT_GLIDE + 1].done = 0xFF; gs.hints[HINT_GLIDE].done = 0xFF; }
        message = rom32(ROM_MESSAGES + 4u * player.helper_kind);
        if (message) text_message_show(message);
    }
    player.helper_kind = NO_HELPER;
    return 1;
}

/* ROM 0x39AA..0x3D62 */
static void pause_task(FrameTask *task) {
    PauseTask *p = (PauseTask *)task;
    switch (p->state) {
    case PAUSE_WAITING:
        if (gs.pause_requested && !gs.engine_paused) open_screen(p);
        break;
    case PAUSE_PLAIN:
        if (pad[0].pressed & PAD_START) unpause(p);
        break;
    case PAUSE_OPENING:
        p->radius_inner = (uint16_t)(p->radius_inner + ((uint16_t)(RING_TARGET - p->radius_inner) >> 2));
        if (p->radius_inner >= RING_REACHED) { p->radius_outer = OUTER; p->state = PAUSE_OPEN; }
        goto turning;
    case PAUSE_OPEN:
        p->radius_outer = (uint16_t)(p->radius_outer - 4);
        if ((uint16_t)p->radius_outer < RING || p->radius_outer > OUTER) p->radius_outer = RING;
        p->radius_inner = RING;
    turning:
        if (p->turn > 0) { p->turn = (int16_t)(p->turn - TURN_STEP); if (p->turn < 0) p->turn = 0; }
        else if (p->turn < 0) { p->turn = (int16_t)(p->turn + TURN_STEP); if (p->turn > 0) p->turn = 0; }
        else if (close_requested(p)) { player.switch_lock--; p->state = PAUSE_CLOSING; }
        draw_ring(p, p->radius_inner, p->radius_outer);
        break;
    case PAUSE_CLOSING: {                                                                    /* ROM 0x3CFE */
        uint16_t r = (uint16_t)(((uint32_t)p->radius_inner << 8) / 0x140u);
        unsigned i;
        p->radius_inner = r;
        if (r >= CLOSED) { draw_ring(p, r, (uint16_t)(0xD2 - 2 * r)); break; }
        for (i = 0; i < ICONS; i++) if (p->icons[i] != NONE) vram_block_free(p->icons[i]);
        if (p->pip != NONE) vram_block_free(p->pip);
        unpause(p);
        break;
    }
    }
}

/* ROM 0x398C */
void pause_screen_start(void) {
    gs.pause_requested = 0;
    frame_task_register(sizeof(PauseTask), PRIORITY, pause_task);
}
