#include "level/trigger_lines.h"
#include "player/player.h"
#include "game.h"
#include <string.h>
#include <stdio.h>

enum { ARENA_BYTES = 0x2000 };
static uint8_t arena[ARENA_BYTES];
static uint32_t arena_used;

/* C only: reads a word from ROM or from the RAM copy of the lines */
uint16_t trigger_lines_u16(uint32_t addr) {
    if (addr >= TRIGGER_ARENA_BASE) { uint32_t o = addr - TRIGGER_ARENA_BASE; return (uint16_t)((arena[o] << 8) | arena[o + 1]); }
    return rom16(addr);
}
/* C only: the same for a byte */
static uint8_t byte_at(uint32_t addr) {
    if (addr >= TRIGGER_ARENA_BASE) return arena[addr - TRIGGER_ARENA_BASE];
    return rom8(addr);
}
/* entries in a list */
static uint32_t count(uint32_t list) { uint32_t n = 0; if (!list) return 0; while (trigger_lines_u16(list + n * TRIGGER_ENTRY_SIZE) != TRIGGER_LIST_END) n++; return n; }

/* C only: empties the RAM copy of the lines */
void trigger_lines_set_u16(uint32_t addr, uint16_t value) {
    if (addr >= TRIGGER_ARENA_BASE) { uint32_t o = addr - TRIGGER_ARENA_BASE; arena[o] = (uint8_t)(value >> 8); arena[o + 1] = (uint8_t)value; }
}

void trigger_lines_reset(void) { arena_used = 0; memset(arena, 0, sizeof arena); }

/* ROM 0x430E4: current lines + rom_list as the new current list; returns the address of the appended part (0 = out of memory) */
uint32_t trigger_lines_append(uint32_t rom_list) {
    uint32_t cur = player.trigger_lines, n0 = count(cur), n1 = count(rom_list), i, size = (n0 + n1) * TRIGGER_ENTRY_SIZE + 2, base, w;
    if (arena_used + size > ARENA_BYTES) { fprintf(stderr, "trigger lines: arena full\n"); return 0; }
    base = arena_used; w = base;
    for (i = 0; i < n0 * TRIGGER_ENTRY_SIZE; i++) arena[w++] = byte_at(cur + i);
    for (i = 0; i < n1 * TRIGGER_ENTRY_SIZE; i++) arena[w++] = byte_at(rom_list + i);
    arena[w++] = TRIGGER_LIST_END >> 8; arena[w++] = TRIGGER_LIST_END & 0xFF;
    arena_used = (w + 1) & ~1u;                                      /* the old copy is not reclaimed: the arena is reset at level start */
    player.trigger_lines = TRIGGER_ARENA_BASE + base;
    return TRIGGER_ARENA_BASE + base + n0 * TRIGGER_ENTRY_SIZE;
}
