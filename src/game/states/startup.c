/* Sega logo screen (ROM 0x8BBA state_startup and its frame task 0x9368..0x958C). The erosion at 0x938C walks consecutive tiles (the tile pointer is not rewound between repetitions), see task_shift_tiles.
 * The logo tiles (0x600 bytes at ROM 0x8D68, 12x4 cells in column-major order) fade in, get eaten away by a diagonal shift while the 240 frame
 * timer runs, then the next screen's FORM is loaded under a fade to white and shown until Start or a timeout, and fades to black. */
#include "states/states.h"
#include "assets/bhc3.h"
#include "assets/form.h"
#include "core/frame_task.h"
#include "core/heap.h"
#include "core/worker.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/vram.h"
#include "audio_ctl.h"
#include "input/pad.h"
#include "object/world.h"
#include "game.h"
#include <string.h>

enum {
    ROM_LOGO_TILES = 0x8D68, ROM_LOGO_PALETTE = 0x8D48, ROM_PALETTE_TABLE = 0x267166,
    ROM_FORM_LOGO_BACKDROP = 0x25DE0E, ROM_FORM_NEXT = 0x249FE4,
    LOGO_TILE_BYTES = 0x600, LOGO_COLS = 12, LOGO_ROWS = 4, LOGO_NAMETABLE_VRAM = 0xC61C, NAMETABLE_ROW_BYTES = 0x80,
    LOGO_PALETTE_LINE_OFFSET = 0x40, LOGO_PALETTE_COLOURS = 0x10, LOGO_PRIORITY = 0x8000,
    LOGO_SHIFT_STEPS = 0x15, HOLD_FRAMES_FIRST = 0xF0, HOLD_FRAMES_SECOND = 0xA0, HOLD_FRAMES_THIRD = 0x69,
    FADE_COLOURS_LINES_1_2_3 = 0x30, BUTTON_START = 0x80, PLANE_B_NAMETABLE_VRAM = 0xE000, PLANE_B_CLEAR_BYTES = 0xE00,
    TILE_BYTES = 32, TILE_ROWS = 8
};

typedef struct LogoTask {
    FrameTask base;
    uint8_t  *tiles;            /* heap copy of the logo tiles, eaten away step by step (big-endian words like the ROM) */
    uint16_t  vram;             /* VRAM address of the logo tiles */
    uint16_t  step;             /* +4 */
} LogoTask;

static uint8_t *next_form;      /* -0x6E34: decompressed FORM waiting for the fade to white to finish */

/* reads a big endian long */
static uint32_t get32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
/* writes a big endian long */
static void     put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static void task_wait_and_fade_out(FrameTask *t);
static void task_wait_fade_done(FrameTask *t);
static void task_show_next_form(FrameTask *t);
static void task_wait_start(FrameTask *t);
static void task_wait_fade_in(FrameTask *t);
static void task_shift_tiles(FrameTask *t);
static void task_finish(FrameTask *t);

/* fade of palette lines 1..3 */
static void fade_whole_screen(FadeMode mode, unsigned delay) { fade_start(mode, NULL, 0, FADE_COLOURS_LINES_1_2_3, delay); }

/* ROM 0x9368 */
static void task_hold_logo(FrameTask *t) {
    if (t->timer) return;
    ((LogoTask *)t)->step = 0;
    t->fn = task_shift_tiles;
    fade_start(FADE_IN_FROM_BLACK, NULL, 0, 0x20, 4);
}

/* ROM 0x938C: one erosion pass over a tile: every row moves one row down and one pixel (4 bits) right, the top row becomes empty */
static void shift_tile_diagonal(uint8_t *tile) {
    int row;
    for (row = TILE_ROWS - 1; row >= 1; row--) put32(tile + row * 4, get32(tile + (row - 1) * 4) >> 4);
    put32(tile, 0);
}
/* Each step erodes the first min(step, 11) + 1 columns; in each column the first min(step / 2, 3) + 1 tiles get one pass (the ROM does not rewind the
 * tile pointer between the repetitions), so after a few steps whole columns are eaten away. */
/* ROM 0x938C: erodes the logo: shifts tiles diagonally, more columns and repetitions as it goes on */
static void task_shift_tiles(FrameTask *t) {
    LogoTask *l = (LogoTask *)t; unsigned cols = l->step < 0xC ? l->step : 0xB, reps = l->step / 2 < 4 ? l->step / 2 : 3, c, r;
    for (c = 0; c <= cols; c++)
        for (r = 0; r <= reps; r++) shift_tile_diagonal(l->tiles + c * NAMETABLE_ROW_BYTES + r * TILE_BYTES);
    l->step++;
    if (l->step != LOGO_SHIFT_STEPS) { dma_queue_add_bytes(DMA_VRAM, l->vram, l->tiles, LOGO_TILE_BYTES / 2); return; }
    vram_block_free(l->vram);
    heap_free(l->tiles);
    t->timer = HOLD_FRAMES_SECOND;
    t->fn = task_wait_start;
}

/* ROM 0x946E */
static void task_wait_start(FrameTask *t) {
    uint32_t len;
    if (!(pad[0].pressed & BUTTON_START) && t->timer) return;
    fade_whole_screen(FADE_TO_WHITE, 3);
    t->fn = task_show_next_form;
    len = rom32(ROM_FORM_NEXT + 4);
    next_form = heap_alloc(len);
    if (!next_form || !bhc3_decompress(g_rom, g_rom_len, ROM_FORM_NEXT, next_form, len)) hw_fatal("startup: cannot decompress the next form");
}

/* ROM 0x94C6: once the screen is white, replace the plane A picture */
static void task_show_next_form(FrameTask *t) {
    FormTargets targets;
    unsigned i;
    if (!fade_finished(FADE_TO_WHITE)) return;
    vram_asset_release(planes[PLANE_B].tag);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    form_load(next_form, &targets, &planes[PLANE_A], NULL);
    heap_free(next_form); next_form = NULL;
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(PLANE_B_NAMETABLE_VRAM));            /* clear the plane B nametable */
    for (i = 0; i < PLANE_B_CLEAR_BYTES / 2; i++) hw_vdp_data(0);
    fade_whole_screen(FADE_IN_FROM_WHITE, 4);
    t->fn = task_wait_fade_in;
}

/* ROM 0x953E */
static void task_wait_fade_in(FrameTask *t) {
    if (!fade_finished(FADE_IN_FROM_WHITE)) return;
    t->timer = HOLD_FRAMES_THIRD;
    t->fn = task_wait_and_fade_out;
}

/* ROM 0x9556 */
static void task_wait_and_fade_out(FrameTask *t) {
    if (!(fade_finished(FADE_TO_WHITE) && (pad[0].pressed & BUTTON_START)) && t->timer) return;
    fade_whole_screen(FADE_TO_BLACK, 3);
    t->fn = task_wait_fade_done;
}

/* ROM 0x958C */
static void task_wait_fade_done(FrameTask *t) {
    if (!fade_finished(FADE_TO_BLACK)) return;
    frame_task_unregister(t);
    state_request(state_title_screen);
}

/* ROM 0x8BBA */
void state_startup(void) {
    unsigned c, r; struct { int32_t address; } logo; LogoTask *task; uint16_t cell;
    gs.collected_pieces = 0; gs.lives = 5;
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    gs.checkpoint_id = 0xFF; gs.checkpoint_level = 0xFF; gs.glide_charges = 0; gs.level_number = 0; gs.death_zones_off = 0;
    vdp_vram_clear(); vdp_vsram_clear();
    audio_stop_all();
    for (c = PLANE_A; c <= PLANE_B; c++) { planes[c].tag = 0xFFFF; planes[c].hscroll = 0; planes[c].vscroll = 0; planes[c].x = 0; planes[c].y = 0; }
    palette_clear();

    {
        int32_t a = vram_block_alloc(LOGO_TILE_BYTES); uint32_t i;
        if (a == VRAM_NONE) hw_fatal("startup: no VRAM");
        logo.address = a;
        hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W((uint16_t)a));
        for (i = 0; i < LOGO_TILE_BYTES / 2; i++) hw_vdp_data(rom16(ROM_LOGO_TILES + i * 2));
    }
    cell = (uint16_t)((logo.address >> 5) + 0x4000);                  /* palette line 2 */
    for (r = 0; r < LOGO_ROWS; r++) {
        hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(LOGO_NAMETABLE_VRAM + r * NAMETABLE_ROW_BYTES));
        for (c = 0; c < LOGO_COLS; c++) hw_vdp_data((uint16_t)(cell + c * LOGO_ROWS + r));
    }
    task = (LogoTask *)frame_task_register(sizeof *task, LOGO_PRIORITY, task_hold_logo);
    task->tiles = heap_alloc(LOGO_TILE_BYTES);
    memcpy(task->tiles, g_rom + ROM_LOGO_TILES, LOGO_TILE_BYTES);
    task->vram = (uint16_t)logo.address;
    task->base.timer = HOLD_FRAMES_FIRST;
    fade_start(FADE_IN_FROM_BLACK, g_rom + ROM_LOGO_PALETTE, LOGO_PALETTE_LINE_OFFSET, LOGO_PALETTE_COLOURS, 1);
    {
        FormTargets targets; memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
        form_load_bhc3(ROM_FORM_LOGO_BACKDROP, &targets, &planes[PLANE_B]);
    }
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    palette_refcount_pin(0x30);
}
