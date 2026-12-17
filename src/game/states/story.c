/* Story screen after START GAME (ROM 0xA2CE): a sky picture on plane B with the spirit's blinking eyes (object template 0xA3F0 + free sprites),
 * four pages of text typed out letter by letter in the 8x16 font, then a fade to black and level 1. Start skips to the end. */
#include "states/states.h"
#include "assets/form.h"
#include "audio_ctl.h"
#include "core/frame_task.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/sprite_task.h"
#include "input/pad.h"
#include "object/world.h"
#include "text/text.h"
#include "game.h"
#include <string.h>

enum {
    ROM_PALETTE_TABLE = 0x267166, ROM_FORM_SKY = 0x25F576, ROM_MENU_PALETTE = 0x267250, ROM_TPL_STORY = 0xA3F0, ROM_TEXT_PAGES = 0xA54A,
    ROM_ANIM_SPIRIT_A = 0x288298, ROM_ANIM_SPIRIT_B = 0x2882E0, PRIORITY_TYPER = 0xC000, PRIORITY_SPRITE_LAYER = 0xA0, SPRITE_FLAGS = 0xA0, SPRITE_BIAS = 4,
    SPRITE_X = 0xA0, SPRITE_Y = 0x60, FADE_ALL = 0x40, TEXT_PLANE_VRAM = 0xC000, TEXT_FIRST_ROW = 0x180, TEXT_CENTRE_CELLS = 0x28, ROW_BYTES = 0x80,
    TYPE_DELAY = 6, NEWLINE_DELAY = 0x28, PAGE_HOLD = 0xF0, FIRST_DELAY = 0x40, PAGES_AFTER_FIRST = 3, TEXT_CLEAR_VRAM = 0xC180, TEXT_CLEAR_WORDS = 0x240,
    ATTR_TEXT = 0xC000, BUTTON_START = 0x80
};

typedef struct TyperTask {
    FrameTask base;
    const uint8_t *text;        /* +0: next character */
    const uint32_t *pages;      /* +4: table of the following pages (ROM addresses) */
    int16_t  pages_left;        /* +8 */
    uint16_t line_vram;         /* +0xA: VRAM address of the next character */
    uint16_t font_vram;         /* +0xC */
    uint32_t page_table;        /* ROM address of the page table */
} TyperTask;

static void task_type(FrameTask *t);
static void task_page_end(FrameTask *t);
static void task_leave(FrameTask *t);

/* ROM address of a text page */
static uint32_t page_ptr(uint32_t table, unsigned i) { return rom32(table + i * 4) & 0xFFFFFF; }

/* ROM 0xA55A: start address of the current line, centred in a 40 cell wide area three rows below the previous line */
static void place_line(TyperTask *ty, uint16_t from_vram) {
    unsigned len = 0; const uint8_t *p = ty->text;
    while (*p && *p++ != '\n') len++;
    ty->line_vram = (uint16_t)(((from_vram & 0xFF80) + TEXT_FIRST_ROW) + ((TEXT_CENTRE_CELLS - len) & 0xFFFE));
}

/* blanks the text rows */
static void clear_text_rows(void) {
    unsigned i;
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(TEXT_CLEAR_VRAM));
    for (i = 0; i < TEXT_CLEAR_WORDS; i++) hw_vdp_data(0);
}

/* Start pressed once the fade-in is over */
static int skip_requested(void) { return fade_finished(FADE_IN_FROM_BLACK) && (pad[0].pressed & BUTTON_START); }

/* ROM 0xA676 */
static void begin_leave(FrameTask *t) { t->fn = task_leave; fade_start(FADE_TO_BLACK, NULL, 0, FADE_ALL, 3); }
/* ROM 0xA68E */
static void task_leave(FrameTask *t) {
    (void)t;
    if (!fade_finished(FADE_TO_BLACK)) return;
    gs.game_state_fn = state_level1; gs.frame_loop_done = 0xFF;
}

/* ROM 0xA584 */
static void task_type(FrameTask *t) {
    TyperTask *ty = (TyperTask *)t; uint8_t c;
    if (skip_requested()) { begin_leave(t); return; }
    if (t->timer) return;
    c = *ty->text++;
    if (c == 0) { t->timer = PAGE_HOLD; t->fn = task_page_end; return; }
    if (c == '\n') { place_line(ty, ty->line_vram); t->timer = NEWLINE_DELAY; return; }
    {
        unsigned glyph = rom8(TEXT_GLYPH_MAP_ROM + ((c - 0x20u) & 0x3F)) * 2u;
        uint16_t tile = (uint16_t)(((ty->font_vram >> 5) | ATTR_TEXT) + glyph);
        hw_vdp_ctrl(0x8F80); hw_vdp_ctrl32(VDP_CMD_VRAM_W(ty->line_vram));
        ty->line_vram = (uint16_t)(ty->line_vram + 2);
        hw_vdp_data(tile); hw_vdp_data((uint16_t)(tile + 1));
        t->timer = TYPE_DELAY;
    }
}

/* ROM 0xA61A */
static void task_page_end(FrameTask *t) {
    TyperTask *ty = (TyperTask *)t;
    if (skip_requested()) { begin_leave(t); return; }
    if (t->timer) return;
    if (--ty->pages_left < 0) { begin_leave(t); return; }
    ty->text = g_rom + page_ptr(ty->page_table, (unsigned)(PAGES_AFTER_FIRST - ty->pages_left));
    t->timer = TYPE_DELAY;
    place_line(ty, TEXT_PLANE_VRAM);
    t->fn = task_type;
    clear_text_rows();
}

/* ROM 0xA500 */
static void typer_start(void) {
    TyperTask *ty = (TyperTask *)frame_task_register(sizeof *ty, PRIORITY_TYPER, task_type);
    ty->page_table = ROM_TEXT_PAGES;
    ty->text = g_rom + page_ptr(ROM_TEXT_PAGES, 0);
    ty->pages_left = PAGES_AFTER_FIRST;
    ty->base.timer = FIRST_DELAY;
    ty->font_vram = form_body_load(g_rom + TEXT_FONT_BODY_ROM);
    place_line(ty, TEXT_PLANE_VRAM);
}

/* ROM 0xA2CE */
void state_story(void) {
    FormTargets targets; unsigned i; SpriteTask *s;
    gs.story_unused_flag = 0;
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    palette_shadow[0] = 0;
    for (i = 1; i < 64; i++) palette_shadow[i] = 0x0EEE;
    palette_reserve(0x20, 8);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    form_load(g_rom + ROM_FORM_SKY, &targets, &planes[PLANE_B], NULL);
    for (i = 0; i < 16; i++) palette_shadow[0x30 + i] = palette_line_colours[0x30 + i] = palette_shadow[i];
    for (i = 0; i < 16; i++) palette_shadow[0x20 + i] = rom16(ROM_MENU_PALETTE + i * 2);
    fade_start(FADE_IN_FROM_BLACK, NULL, 0, FADE_ALL, 8);
    fade_start(FADE_ROTATE_RIGHT, NULL, 0x0A, 2, 12);
    fade_start(FADE_ROTATE_RIGHT, NULL, 0x1C, 2, 12);
    fade_start(FADE_ROTATE_RIGHT, NULL, 0x6A, 2, 12);
    fade_start(FADE_ROTATE_RIGHT, NULL, 0x7C, 2, 12);
    world_spawn(ROM_TPL_STORY);                                                       /* ROM 0xA39C */
    s = sprite_task_spawn(ROM_ANIM_SPIRIT_A, SPRITE_X, SPRITE_Y, SPRITE_FLAGS, PRIORITY_SPRITE_LAYER);
    if (s) s->sa.timer_bias = SPRITE_BIAS;
    s = sprite_task_spawn(ROM_ANIM_SPIRIT_B, SPRITE_X, SPRITE_Y, SPRITE_FLAGS, PRIORITY_SPRITE_LAYER);
    if (s) s->sa.timer_bias = SPRITE_BIAS;
    typer_start();
}
