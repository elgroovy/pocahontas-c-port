/* Pocahontas - portable game core (C99).
 * Game variables are fields of GameState `gs` (state.h); all hardware access goes through hw.h. */
#ifndef GAME_H
#define GAME_H
#include <stdint.h>
#include <stddef.h>
#include "state.h"
#include "rom_map.h"

extern const uint8_t *g_rom;            /* ROM image (tables, tiles, text, levels) */
extern size_t         g_rom_len;

static inline uint8_t  rom8 (uint32_t a) { return a < g_rom_len ? g_rom[a] : 0xFF; }
static inline uint16_t rom16(uint32_t a) { return (uint16_t)((rom8(a) << 8) | rom8(a + 1)); }
static inline uint32_t rom32(uint32_t a) { return ((uint32_t)rom16(a) << 16) | rom16(a + 2); }

#include "hw.h"

void game_main(void);                    /* never returns */
#endif
