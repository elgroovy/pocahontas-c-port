/* 8x16 text on the scroll planes (ROM 0x13646 text_draw_string, 0x13600.. helpers, 0xA0BA plane_b_draw_text_line).
 * Every character is two stacked tiles; the font tiles are one BODY chunk in VRAM and a 64 byte table maps ASCII (from 0x20) to a glyph number. */
#ifndef TEXT_H
#define TEXT_H
#include <stdint.h>
#include "gfx/plane.h"

enum { TEXT_GLYPH_MAP_ROM = 0x1BDE6, TEXT_FONT_BODY_ROM = 0x19068, TEXT_ATTR_PLANE_B = 0xE000 };

/* x, y in cells. '\\n' returns to x and moves down by the byte that follows it. attr = priority / palette bits OR-ed into the cells. */
void text_draw_string(const Plane *plane, unsigned x, unsigned y, const char *s, uint16_t font_vram, uint16_t attr);
/* Uploads the font tiles (BODY chunk at TEXT_FONT_BODY_ROM) once and returns their VRAM address (stored in gs.font_vram). */
uint16_t text_font_load(void);
/* ROM 0xA0BA: draws on plane B with the menu attributes and the loaded font. */
void text_draw_plane_b(unsigned x, unsigned y, const char *s);
enum { ROM_TEXT_HINT_SWITCH = 0x117F8 };   /* "Pocahontas and Meeko can help each other solve puzzles! Press 'c' to switch between them" */
/* ROM 0x10A22 (text/message_box.c): shows the message record at rom_text (style byte, y byte, text) once the game allows it; the game stops while it is open. */
void text_message_show(uint32_t rom_text);
void text_message_reset_ended(void);
int  text_message_ended(void);     /* RAM -0x6D92: no message box is open */
#endif
