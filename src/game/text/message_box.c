/* The message box (ROM 0x10A22 .. 0x1170E): a framed text box that grows from its centre, stops the game, waits for Start and shrinks again.
 * Used for the hints ("Press C to switch"), the pause text and the dialogues.
 *
 * A message record in the ROM is: style byte, y byte, the text ('\n' ends a line, 0 ends the text). The low nibble of the style makes it a hint
 * that only shows while the hints option is on; the high nibble selects a speaker banner.
 * The box is made of two parts: the text is a map of nametable cells written over plane A (the glyph tiles are loaded to VRAM for the box), and
 * the frame is sprites (four corners, strips along the edges) that grow with the scale. Every cell is 8x8; a character is two cells tall.
 * Names: message_* */
#include "text/text.h"
#include "assets/form.h"
#include "core/frame_task.h"
#include "core/heap.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "input/pad.h"
#include "player/player.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    ROM_GLYPH_MAP = 0x11798,                      /* ASCII (from 0x20, upper case) -> glyph number of the message font */
    ROM_FONT_SMALL = 0x267728, ROM_FONT_LARGE = 0x268270,          /* 64 bytes (two tiles) per glyph, for style < 0x20 / >= 0x20 */
    ROM_FRAME_TILES_SMALL = 0x267410, ROM_FRAME_TILES_LARGE = 0x267598,   /* BODY chunks: 4 tiles top/bottom strip, 4 left/right strip, 4 corner */
    GLYPH_BYTES = 64, STYLE_HINT_MASK = 0x0F, STYLE_PORTRAIT_MASK = 0xF0, STYLE_LARGE_FONT_FROM = 0x20,
    SCALE_FULL = 0x100, SCALE_GROW_STEP = 0xC, SCALE_SHRINK_STEP = 0x10,
    CENTRE_X = 0xA0, SPRITE_BIAS = 0x80, MESSAGE_LAYER = 0xE0, FRAME_TASK_PRIORITY = 0x3F00,
    CORNER_SIZE = 0x500, STRIP_H_SIZE = 0xC00, STRIP_V_SIZE = 0x300, SPRITE_PRIORITY = 0x8000,
    TILE_STRIP_H = 0, TILE_STRIP_V = 4, TILE_CORNER = 8, ATTR_HFLIP = 0x800, ATTR_VFLIP = 0x1000,
    PLAYER_STATE_IDLE = 1, PLAYER_STATE_WAIT_B = 0x11, CHARACTER_POCAHONTAS = 1, LINE_BREAK = '\n', FIRST_PRINTABLE = 0x21, LOWER_CASE_FROM = 0x61
};

typedef struct MessageBox {
    FrameTask t;
    uint32_t  text;                 /* ROM address of the first character (after the style and y bytes) */
    uint8_t   style;
    uint8_t   y_byte;               /* the box is centred 8 * y_byte pixels below the top of the screen */
    uint16_t  chars, rows;          /* width in characters (even) and height in 8 pixel cells (two per line) */
    int16_t   scale;                /* 0x100 = collapsed to a point, 0 = full size */
    uint16_t  frame_vram, glyph_vram;
    uint16_t *map;                  /* rows x chars nametable words */
    int16_t   plane_x, plane_y;     /* position of the plane while the box is open (the game is stopped) */
    int16_t   hscroll, vscroll;     /* its scroll registers */
    int16_t   centre_x, centre_y;   /* of the box on the screen, aligned to the plane's 8 pixel grid */
    uint8_t   pending_pages;       /* another record follows this one */
    uint32_t  next_record;
    uint16_t  banner_vram;
} MessageBox;

static int message_ended = 1;       /* RAM -0x6D92: set when the box has gone */

/* ---- text measuring (ROM 0x113C6 / 0x113F6) ---- */
/* width of the widest line; a line break counts as a character of the line that follows it (as in the ROM) */
/* ROM 0x113C6: length of the widest line of the text */
static unsigned message_text_width(uint32_t p) {
    unsigned widest = 0, cur = 0; uint8_t c;
    while ((c = rom8(p)) != 0) {
        if (c == LINE_BREAK) { if (cur > widest) widest = cur; cur = 0; }
        cur++; p++;
    }
    return cur > widest ? cur : widest;
}
/* number of line breaks (the second result of the same routine) */
static unsigned message_text_lines(uint32_t p) { unsigned n = 0; for (; rom8(p); p++) if (rom8(p) == LINE_BREAK) n++; return n; }
/* ROM 0x113F6: characters up to the next line break or the end */
static unsigned message_line_length(uint32_t p) { unsigned n = 0; while (rom8(p) && rom8(p) != LINE_BREAK) { n++; p++; } return n; }
/* lower case is folded to upper case */
static uint8_t message_upper(uint8_t c) { return c >= LOWER_CASE_FROM ? (uint8_t)(c - 0x20) : c; }

/* the styles that carry a speaker banner (0x20 does not): the ROM address of its tiles, 0 for the others */
static uint32_t style_banner(uint8_t style) {
    static const uint32_t banners[9] = { 0, 0x268DB0, 0, 0x268E78, 0x269000, 0x2690A8, 0x2692C0, 0x2691F8, 0x269170 };   /* ROM 0x115E8 */
    unsigned kind = (style & STYLE_PORTRAIT_MASK) >> 4;
    return kind < 9 ? banners[kind] : 0;
}
static int style_has_portrait(uint8_t style) { return style_banner(style) != 0; }

/* ROM 0x115D2..0x11796: loads the banner and lays its tiles along the first row of the box */
static void message_banner_build(MessageBox *m) {
    uint32_t chunk = style_banner(m->style), size; unsigned i, tiles; int32_t at; uint16_t tile;
    m->banner_vram = 0xFFFF;
    if (!chunk) return;
    size = rom32(chunk + 4);
    at = vram_block_alloc((uint16_t)size);
    if (at == VRAM_NONE) return;
    m->banner_vram = (uint16_t)at;
    dma_queue_add_bytes(DMA_VRAM, m->banner_vram, g_rom + chunk + 8, (uint16_t)(size / 2));
    tile = (uint16_t)((m->banner_vram >> 5) | gs.hud_palette | SPRITE_PRIORITY);
    tiles = size / 32;
    for (i = 0; i < tiles && i < (unsigned)m->chars * m->rows; i++) m->map[i] = (uint16_t)(tile + i);
}

/* ---- glyphs and the cell map (ROM 0x11410 / 0x1146A / 0x114E8) ---- */
/* The distinct printable characters of the text in order of first appearance (index 0 is the blank). Returns their number. */
/* ROM 0x11428: collects each distinct character of the text once (space first) */
static unsigned message_glyph_list(uint32_t p, uint8_t list[64]) {
    unsigned n = 1; uint8_t c; list[0] = ' ';
    while ((c = rom8(p++)) != 0) {
        unsigned i;
        if (c <= ' ') continue;
        c = message_upper(c);
        for (i = 0; i < n; i++) if (list[i] == c) break;
        if (i == n && n < 64) list[n++] = c;
    }
    return n;
}

/* ROM 0x1148E: copies the collected glyphs of the message font to VRAM */
static void message_glyphs_upload(const MessageBox *m, const uint8_t *list, unsigned n) {
    unsigned i, k; uint32_t font = m->style < STYLE_LARGE_FONT_FROM ? ROM_FONT_SMALL : ROM_FONT_LARGE;
    hw_vdp_ctrl(VDP_REG(15, 2)); hw_vdp_ctrl32(VDP_CMD_VRAM_W(m->glyph_vram));
    for (i = 0; i < n; i++) {
        uint32_t src = font + (uint32_t)rom8(ROM_GLYPH_MAP + (list[i] - 0x20u)) * GLYPH_BYTES;
        for (k = 0; k < GLYPH_BYTES; k += 2) hw_vdp_data(rom16(src + k));
    }
}

/* ROM 0x114E8: builds the box's cell map: blank cells, then each line centred */
static void message_map_build(MessageBox *m, const uint8_t *list, unsigned n) {
    uint16_t blank = (uint16_t)((m->glyph_vram >> 5) + gs.hud_palette) | SPRITE_PRIORITY;
    unsigned cells = (unsigned)m->chars * m->rows, line_start = 0, col, i; uint32_t p = m->text;
    uint8_t c;
    for (i = 0; i < cells; i++) m->map[i] = blank;
    if (style_has_portrait(m->style)) line_start = m->chars;                 /* the portrait styles start one cell row lower */
    col = (m->chars - message_line_length(p)) / 2 + ((m->chars - message_line_length(p)) & 1);
    while ((c = rom8(p++)) != 0) {
        if (c == LINE_BREAK) {
            line_start += (unsigned)m->chars * 2;
            col = (m->chars - message_line_length(p)) / 2 + ((m->chars - message_line_length(p)) & 1);
            continue;
        }
        if (c < ' ') continue;
        if (c == ' ') { col++; continue; }
        c = message_upper(c);
        for (i = 0; i < n; i++) if (list[i] == c) break;
        if (i < n && line_start + col < cells) {
            uint16_t tile = (uint16_t)(blank + i * 2);
            m->map[line_start + col] = tile;
            if (line_start + col + m->chars < cells) m->map[line_start + col + m->chars] = (uint16_t)(tile + 1);
        }
        col++;
    }
}

/* ---- plane cells ---- */
/* screen x of a column of the box */
static int message_cell_screen_x(const MessageBox *m, unsigned col) { return m->centre_x - (int)m->chars * 4 + (int)col * 8; }
/* screen y of a row of the box */
static int message_cell_screen_y(const MessageBox *m, unsigned row) { return m->centre_y - (int)m->rows * 4 + (int)row * 8; }

/* nametable address under a screen position */
static uint16_t message_cell_address(const MessageBox *m, int sx, int sy) {
    const Plane *pl = &planes[gs.plane_swap ? PLANE_B : PLANE_A];
    unsigned cx = (unsigned)(((sx - m->hscroll) >> 3) & (pl->width_cells - 1)), cy = (unsigned)(((sy + m->vscroll) >> 3) & (pl->height_cells - 1));
    return (uint16_t)(pl->nametable + (cy * pl->width_cells + cx) * 2);
}

/* ROM 0x10EB8: writes one cell of the box into the foreground nametable */
static void message_cell_write(const MessageBox *m, int sx, int sy, uint16_t value) {
    hw_vdp_ctrl(VDP_REG(15, 2)); hw_vdp_ctrl32(VDP_CMD_VRAM_W(message_cell_address(m, sx, sy))); hw_vdp_data(value);
}

/* puts back the map tile the plane shows at the cell */
/* ROM 0x10FCA / 0x11002: puts the level's own tile back where the box no longer covers it */
static void message_cell_restore(const MessageBox *m, int sx, int sy) {
    Plane *pl = &planes[gs.plane_swap ? PLANE_B : PLANE_A]; uint16_t out[1] = { 0 };
    int tx = (m->plane_x + sx) >> 3, ty = (m->plane_y + sy) >> 3;
    if (pl->fill_row) pl->fill_row(pl, out, tx, ty, 1);
    message_cell_write(m, sx, sy, out[0]);
}

/* the cells under the part of the box that has grown so far are the text, the others the level; half sizes in pixels */
/* ROM 0x10DC2: draws the cells inside the current box size and restores the others */
static void message_cells_update(const MessageBox *m, int half_w, int half_h) {
    unsigned col, row;
    for (row = 0; row < m->rows; row++)
        for (col = 0; col < m->chars; col++) {
            int sx = message_cell_screen_x(m, col), sy = message_cell_screen_y(m, row);
            int inside = abs(sx + 4 - m->centre_x) <= half_w && abs(sy + 4 - m->centre_y) <= half_h;
            if (inside) message_cell_write(m, sx, sy, m->map[row * m->chars + col]);
            else message_cell_restore(m, sx, sy);
        }
}

/* ---- the frame (ROM 0x1114E) ---- */
static void frame_sprite(int y, int size, unsigned tile, unsigned flips, int x) {
    sprite_entry_append((uint16_t)y, (uint8_t)(size >> 8), (uint16_t)(tile | SPRITE_PRIORITY | gs.hud_palette | flips), (uint16_t)x);
}

/* ROM 0x1114E: draws the frame from sprites: four corners, then strips along the edges */
static void message_frame_draw(const MessageBox *m, int half_w, int half_h) {
    unsigned base = m->frame_vram >> 5;
    int y = m->centre_y + SPRITE_BIAS, x = m->centre_x + SPRITE_BIAS, n, rest, i;
    sprite_layer_begin(MESSAGE_LAYER);
    frame_sprite(y - half_h - 0x10, CORNER_SIZE, base + TILE_CORNER, 0, x - half_w - 0x10);
    frame_sprite(y - half_h - 0x10, CORNER_SIZE, base + TILE_CORNER, ATTR_HFLIP, x + half_w);
    frame_sprite(y + half_h, CORNER_SIZE, base + TILE_CORNER, ATTR_VFLIP, x - half_w - 0x10);
    frame_sprite(y + half_h, CORNER_SIZE, base + TILE_CORNER, ATTR_HFLIP | ATTR_VFLIP, x + half_w);
    n = (half_w * 2 + 7) >> 3; rest = n & 3; n >>= 2;                              /* horizontal strips: 32 pixels each, then the rest */
    for (i = 0; i < n; i++) {
        frame_sprite(y - half_h - 8, STRIP_H_SIZE, base + TILE_STRIP_H, 0, x - half_w + i * 0x20);
        frame_sprite(y + half_h, STRIP_H_SIZE, base + TILE_STRIP_H, ATTR_VFLIP, x - half_w + i * 0x20);
    }
    if (rest) {
        int size = (rest - 1) << 10;
        frame_sprite(y - half_h - 8, size, base + TILE_STRIP_H, 0, x - half_w + n * 0x20);
        frame_sprite(y + half_h, size, base + TILE_STRIP_H, ATTR_VFLIP, x - half_w + n * 0x20);
    }
    n = (half_h * 2 + 7) >> 3; rest = n & 3; n >>= 2;                              /* vertical strips */
    for (i = 0; i < n; i++) {
        frame_sprite(y - half_h + i * 0x20, STRIP_V_SIZE, base + TILE_STRIP_V, 0, x - half_w - 8);
        frame_sprite(y - half_h + i * 0x20, STRIP_V_SIZE, base + TILE_STRIP_V, ATTR_HFLIP, x + half_w);
    }
    if (rest) {
        int size = (rest - 1) << 8;
        frame_sprite(y - half_h + n * 0x20, size, base + TILE_STRIP_V, 0, x - half_w - 8);
        frame_sprite(y - half_h + n * 0x20, size, base + TILE_STRIP_V, ATTR_HFLIP, x + half_w);
    }
}

/* half width and height at the current scale */
static void message_sizes(const MessageBox *m, int *half_w, int *half_h) {
    unsigned f = (unsigned)(SCALE_FULL - m->scale);
    *half_w = (int)(((((unsigned)m->chars << 2) & 0xFFF8u) * f) >> 8);
    *half_h = (int)(((((unsigned)m->rows << 2) & 0xFFFCu) * f) >> 8);
}

/* ---- the task ---- */
static void message_start(uint32_t record);
static void message_state_grow(FrameTask *t);
static void message_state_wait(FrameTask *t);
static void message_state_shrink(FrameTask *t);

static void message_state_grow(FrameTask *t) {                                     /* ROM 0x10CE6 */
    MessageBox *m = (MessageBox *)t; int hw, hh;
    m->scale = (int16_t)(m->scale - SCALE_GROW_STEP);
    if (m->scale < 0) { m->scale = 0; t->fn = message_state_wait; }
    message_sizes(m, &hw, &hh);
    message_frame_draw(m, hw, hh);
    message_cells_update(m, hw, hh);
}

static void message_state_wait(FrameTask *t) {                                     /* ROM 0x10D0A: until Start is pressed */
    MessageBox *m = (MessageBox *)t; int hw, hh;
    message_sizes(m, &hw, &hh);
    message_frame_draw(m, hw, hh);
    if ((pad[0].pressed | pad[1].pressed) & PAD_START) t->fn = message_state_shrink;
}

static void message_open(uint32_t record);

static void message_finish(MessageBox *m) {                                        /* ROM 0x10D3E */
    vram_asset_release(m->frame_vram);
    vram_block_free(m->glyph_vram);
    if (m->banner_vram != 0xFFFF) vram_block_free(m->banner_vram);
    heap_free(m->map);
    if (m->pending_pages) {                                                          /* ROM 0x10D74: the next page, the game stays stopped */
        uint32_t next = m->next_record;
        frame_task_unregister(&m->t);
        message_open(next);
        return;
    }
    gs.engine_paused = 0; gs.plane_scroll_frozen = 0; message_ended = 1;
    gs.snapshot_pending = 1;
    frame_task_unregister(&m->t);
}

static void message_state_shrink(FrameTask *t) {                                   /* ROM 0x10D26 */
    MessageBox *m = (MessageBox *)t; int hw, hh;
    m->scale = (int16_t)(m->scale + SCALE_SHRINK_STEP);
    if (m->scale > SCALE_FULL) { message_cells_update(m, 0, 0); message_finish(m); return; }
    message_sizes(m, &hw, &hh);
    message_frame_draw(m, hw, hh);
    message_cells_update(m, hw, hh);
}

/* ROM 0x10A9E / 0x10AB8: opens the box for the record */
static void message_open(uint32_t record) {
    MessageBox *m; uint8_t list[64]; unsigned n, lines; const Plane *pl = &planes[gs.plane_swap ? PLANE_B : PLANE_A];
    m = (MessageBox *)frame_task_register(sizeof *m, FRAME_TASK_PRIORITY, message_state_grow);
    if (!m) return;
    m->style = rom8(record); m->y_byte = rom8(record + 1); m->text = record + 2;
    { uint32_t end = m->text; while (rom8(end)) end++;                                  /* ROM 0x11452 */
      m->pending_pages = rom8(end + 1) != 0;
      m->next_record = (end + 3) & ~1u; }
    lines = message_text_lines(m->text);
    m->chars = (uint16_t)((message_text_width(m->text) + 1) & ~1u);
    m->rows = (uint16_t)(lines * 2 + (style_has_portrait(m->style) ? 1 : 0));
    m->scale = SCALE_FULL;
    m->plane_x = plane_x_px(pl); m->plane_y = plane_y_px(pl); m->hscroll = pl->hscroll; m->vscroll = pl->vscroll;
    m->centre_x = (int16_t)(CENTRE_X + (m->hscroll & 7));
    m->centre_y = (int16_t)(m->y_byte * 8 - (m->vscroll & 7) + ((m->rows & 1) ? 4 : 0));
    m->map = heap_alloc((size_t)m->chars * m->rows * sizeof *m->map + 2);
    m->frame_vram = form_body_load(g_rom + (m->style < STYLE_LARGE_FONT_FROM ? ROM_FRAME_TILES_SMALL : ROM_FRAME_TILES_LARGE));
    n = message_glyph_list(m->text, list);
    m->glyph_vram = (uint16_t)vram_block_alloc((uint16_t)(n * GLYPH_BYTES));
    message_glyphs_upload(m, list, n);
    message_map_build(m, list, n);
    message_banner_build(m);
}

/* ROM 0x10A9E: stops the game and opens the first page */
static void message_start(uint32_t record) {
    message_open(record);
    gs.engine_paused = 0xFF; message_ended = 0;
    sprite_table_snapshot();
    palette_set_acquire(1, 0);
}

/* ROM 0x10A56: waits until the game is in a state where a message may open (Pocahontas standing), then opens it */
typedef struct MessageWait { FrameTask t; uint32_t record; } MessageWait;
/* ROM 0x10A56: waits until a message may open (no pause, Pocahontas standing), then opens it */
static void message_wait_state(FrameTask *t) {
    MessageWait *w = (MessageWait *)t;
    if (gs.camera_jump_pending) return;
    if (gs.player_character_id == CHARACTER_POCAHONTAS && player.object->state_id != PLAYER_STATE_IDLE && player.object->state_id != PLAYER_STATE_WAIT_B) return;
    if (gs.engine_paused) return;
    message_ended = 0;
    message_start(w->record);
    frame_task_unregister(t);
}

/* ROM 0x10A22 */
void text_message_show(uint32_t record) {
    MessageWait *w;
    if (gs.demo_mode) return;                                                      /* no messages in the demo */
    if (!gs.hints_enabled && (rom8(record) & STYLE_HINT_MASK)) return;                 /* hints are off */
    w = (MessageWait *)frame_task_register(sizeof *w, FRAME_TASK_PRIORITY, message_wait_state);
    if (w) w->record = record;
}

/* reports the "box has gone" flag (-0x6D92) that the closing step sets */
/* sf -0x6D92: the end scene clears the flag before it waits for its own message */
void text_message_reset_ended(void) { message_ended = 0; }

/* reports the flag */
int text_message_ended(void) { return message_ended; }
