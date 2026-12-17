#include "text/text.h"
#include "assets/form.h"
#include "game.h"
#include <stdio.h>

/* ROM 0x13646 (+ 0x1367E: one glyph) */
void text_draw_string(const Plane *plane, unsigned x, unsigned y, const char *s, uint16_t font_vram, uint16_t attr) {
    unsigned cx = x;
    while ((uint8_t)*s) {
        uint8_t c = (uint8_t)*s++;
        if (c == '\n') { cx = x; y += (uint8_t)*s++; continue; }
        {
            unsigned glyph = rom8(TEXT_GLYPH_MAP_ROM + ((c - 0x20u) & 0xFF));
            uint16_t tile = (uint16_t)((((glyph << 6) + font_vram) >> 5) | attr);
            uint16_t addr = (uint16_t)(plane->nametable + (y * 2u * plane->width_cells) + cx * 2u);
            hw_vdp_ctrl(0x8F80); hw_vdp_ctrl32(VDP_CMD_VRAM_W(addr));         /* auto increment 0x80: one cell down */
            hw_vdp_data(tile); hw_vdp_data((uint16_t)(tile + 1));
        }
        cx++;
    }
}

/* loads the text font's BODY chunk into VRAM */
uint16_t text_font_load(void) { gs.font_vram = form_body_load(g_rom + TEXT_FONT_BODY_ROM); return gs.font_vram; }

/* ROM 0xA0BA: draws on plane B with the menu attributes and the loaded font. */
void text_draw_plane_b(unsigned x, unsigned y, const char *s) { text_draw_string(&planes[PLANE_B], x, y, s, gs.font_vram, TEXT_ATTR_PLANE_B); }

