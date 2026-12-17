#include "palette.h"
#include "game.h"
#include <string.h>

typedef struct { uint16_t line_code; uint16_t use_count; } PaletteSlot;

uint16_t palette_display[PALETTE_COLOURS];
uint16_t palette_shadow[PALETTE_COLOURS];
uint16_t           palette_line_colours[PALETTE_COLOURS];      /* a5-0x69F8: colours currently assigned to each CRAM line */
static uint16_t    colour_refcount[PALETTE_COLOURS];   /* a5-0x6A78 */
static uint32_t    slot_set[PALETTE_SLOTS];            /* a5-0x6978: ROM address of each slot's palette set */
static PaletteSlot slot_state[PALETTE_SLOTS];          /* a5-0x68F8 */

enum { HUD_SLOT = 1,                                   /* gs.hud_palette is the line of this slot (-0x68F4), the player's set */
       COLOUR_MASK_EQUAL = 0x0EEE,                     /* palette comparison ignores the unused low bit of each channel */
       DIM_TRIGGER_CAMERA_X = 0x0A00,                  /* level 3: dimming starts beyond this scroll position */
       DIM_TRIGGER_SET_COLOURS_ROM = 0x267232,         /* long (colours 1 and 2) that selects the lighter dimming shift */
       PLAYER_FLAG_NO_DIM = 0x40 };

/* records the line of a slot, slot 1 is mirrored for the HUD (-0x68F4) */
static void slot_set_line(unsigned slot, uint16_t line) { slot_state[slot].line_code = line; if (slot == HUD_SLOT) gs.hud_palette = line; }
/* copies one slot's colour set to another */
uint32_t palette_slot_copy(unsigned dst, unsigned src) { slot_set[dst] = slot_set[src]; return slot_set[dst]; }

/* line number of a line code */
static unsigned line_of(uint16_t line_code) { return (line_code >> 13) & 3; }

/* Visits the colour indices of a set: calls fn(index, colour) for each set mask bit, in the original's order. */
/* walks the colours a set's mask names */
static void for_each_set_colour(uint32_t set_rom, void (*fn)(unsigned idx, uint16_t colour, void *ctx), void *ctx) {
    uint16_t mask = rom16(set_rom); uint32_t p = set_rom + 2; unsigned idx = 0;
    do {
        int carry = (mask & 0x8000) != 0; mask = (uint16_t)(mask << 1);
        if (carry) { fn(idx, rom16(p), ctx); p += 2; }
        idx++;
    } while (mask != 0);
}

/* ROM 0x74D48 palette_refcount_clear */
void palette_refcount_clear(void) { memset(colour_refcount, 0, sizeof colour_refcount); }
void palette_reserve(unsigned first, unsigned count) { unsigned i; for (i = first; i < first + count && i < PALETTE_COLOURS; i++) { colour_refcount[i] = 1; palette_line_colours[i] = 0xFFFF; } }
void palette_refcount_pin(unsigned colours) { unsigned i; for (i = 0; i < colours && i < PALETTE_COLOURS; i++) colour_refcount[i] = 1; }

/* ROM 0x74D12 palette_mgr_init */
void palette_mgr_init(uint32_t table_rom, uint16_t backdrop) {
    unsigned i;
    palette_line_colours[0] = backdrop; palette_shadow[0] = backdrop;
    for (i = 0; i < PALETTE_SLOTS; i++) { slot_set[i] = rom32(table_rom + 4 * i); slot_set_line(i, PALETTE_LINE_NONE); slot_state[i].use_count = 0; }
    gs.palette_fade_level = 0;
    palette_refcount_clear();
}

/* ROM 0x74D32: every slot gives up its line, no colour is in use any more */
void palette_slots_release_all(void) {
    unsigned i;
    for (i = 0; i < PALETTE_SLOTS; i++) { slot_set_line(i, PALETTE_LINE_NONE); slot_state[i].use_count = 0; }
    palette_refcount_clear();
}

/* ROM 0x74D58 palette_find_line: per line count the in-use colours that already match (0xFF = a used colour differs), choose the line with the most matches. */
uint16_t palette_find_line(uint32_t set_rom) {
    unsigned score[4], line, i, best_line = 0, best = 0; uint16_t mask; uint32_t p;
    for (line = 0; line < 4; line++) {
        score[line] = 0; mask = rom16(set_rom); p = set_rom + 2;
        for (i = 0; i < 16; i++) {
            int has = (mask & 0x8000) != 0; mask = (uint16_t)(mask << 1);
            if (!has) continue;
            { uint16_t c = rom16(p); p += 2;
              if (colour_refcount[line * 16 + i] == 0) continue;
              if ((uint16_t)(c - palette_line_colours[line * 16 + i]) & COLOUR_MASK_EQUAL) { score[line] = 0xFF; break; }
              score[line]++; }
        }
    }
    if (score[0] == 0xFF && score[1] == 0xFF && score[2] == 0xFF && score[3] == 0xFF) return PALETTE_LINE_NONE;
    best = score[0];
    for (line = 1; line < 4; line++)
        if (best == 0xFF || (score[line] != 0xFF && score[line] >= best)) { best = score[line]; best_line = line; }
    return (uint16_t)(best_line << 13);
}

/* Fade: reduces each channel by the fade level, clamping at 0 (R from the given colour, G and B from the raw source colour as the original does). */
/* applies the fade level to a colour */
static uint16_t fade_colour(uint16_t first_channel_src, uint16_t raw, uint16_t level) {
    int r = (first_channel_src & 0x00E) - level, g = (raw & 0x0E0) - (level << 4), b = (raw & 0xE00) - (level << 8);
    return (uint16_t)((r > 0 ? r : 0) | (g >= 0 ? g : 0) | (b >= 0 ? b : 0));
}

/* ROM 0x74DE4 palette_set_write_line */
void palette_set_write_line(uint32_t set_rom, uint16_t line_code) {
    unsigned base = line_of(line_code) * 16, i; int dim = 0, light = 0;
    uint16_t mask = rom16(set_rom); uint32_t p = set_rom + 2; unsigned idx = 0;
    do {                                                    /* copy the set into the line */
        int carry = (mask & 0x8000) != 0; mask = (uint16_t)(mask << 1);
        if (carry) { palette_line_colours[base + idx] = rom16(p); p += 2; }
        idx++;
    } while (mask != 0);
    if (!(gs.player_flags & PLAYER_FLAG_NO_DIM) && gs.level_number == 3 && gs.camera_x > DIM_TRIGGER_CAMERA_X) {
        dim = 1;
        light = (((uint32_t)palette_line_colours[base + 1] << 16) | palette_line_colours[base + 2]) == rom32(DIM_TRIGGER_SET_COLOURS_ROM);
    }
    for (i = 0; i < 16; i++) {
        uint16_t raw = palette_line_colours[base + i], shown = raw;
        if (dim) shown = light ? (uint16_t)((raw >> 1) & 0x666) : (uint16_t)((raw >> 2) & 0x222);
        palette_shadow[base + i] = shown;
        palette_display[base + i] = gs.palette_fade_level ? fade_colour(shown, raw, gs.palette_fade_level) : shown;
    }
}

/* one more user of a colour */
static void count_up(unsigned idx, uint16_t colour, void *ctx) { (void)colour; colour_refcount[*(unsigned *)ctx + idx]++; }
/* one user less of a colour */
static void count_down(unsigned idx, uint16_t colour, void *ctx) { (void)colour; colour_refcount[*(unsigned *)ctx + idx]--; }

/* ROM 0x74F54 palette_set_acquire */
uint16_t palette_set_acquire(unsigned slot, int skip_write) {
    PaletteSlot *s = &slot_state[slot]; uint16_t line = s->line_code; unsigned base;
    if (line == PALETTE_LINE_NONE) {
        line = palette_find_line(slot_set[slot]); slot_set_line(slot, line);
        if (line == PALETTE_LINE_NONE) return line;
        if (!skip_write) palette_set_write_line(slot_set[slot], line);
    }
    s->use_count++;
    base = line_of(line) * 16;
    for_each_set_colour(slot_set[slot], count_up, &base);
    return line;
}

/* ROM 0x74FA6 palette_set_release */
void palette_set_release(unsigned slot) {
    PaletteSlot *s = &slot_state[slot]; unsigned base;
    if (s->line_code == PALETTE_LINE_NONE) return;
    base = line_of(s->line_code) * 16;
    if (--s->use_count == 0) slot_set_line(slot, PALETTE_LINE_NONE);
    for_each_set_colour(slot_set[slot], count_down, &base);
}

/* ROM 0x74FE8 palette_set_acquire_direct */
uint16_t palette_set_acquire_direct(uint32_t set_rom, int skip_write) {
    uint16_t line = palette_find_line(set_rom); unsigned base;
    if (line == PALETTE_LINE_NONE) return line;
    if (!skip_write) palette_set_write_line(set_rom, line);
    base = line_of(line) * 16;
    for_each_set_colour(set_rom, count_up, &base);
    return line;
}

/* ROM 0x75018 palette_refcount_release_direct */
void palette_refcount_release_direct(uint32_t set_rom, uint16_t line_code) {
    unsigned base = line_of(line_code) * 16;
    for_each_set_colour(set_rom, count_down, &base);
}

/* ROM 0x1024 palette_clear */
void palette_clear(void) {
    unsigned i;
    memset(palette_shadow, 0, sizeof palette_shadow);
    hw_vdp_ctrl(VDP_REG(15, 2)); hw_vdp_ctrl32(VDP_CMD_CRAM_W(0));
    for (i = 0; i < PALETTE_COLOURS; i++) hw_vdp_data(0);
}
