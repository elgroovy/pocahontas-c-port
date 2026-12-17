/* Trigger lines (ROM 0x430E4 trigger_lines_append): the level's list of 10-byte entries (x1, y, x2, type, ..., 0x8000 ends) read by
 * player_trigger_line_find. Actors append lines of their own at run time; the original builds a merged copy in the heap. Addresses of such
 * copies are kept in a private arena and distinguished from ROM addresses by TRIGGER_ARENA_BASE. */
#ifndef TRIGGER_LINES_H
#define TRIGGER_LINES_H
#include <stdint.h>

enum { TRIGGER_ARENA_BASE = 0x10000000u, TRIGGER_ENTRY_SIZE = 10, TRIGGER_LIST_END = 0x8000 };

uint16_t trigger_lines_u16(uint32_t addr);                 /* word at a ROM or arena address */
uint32_t trigger_lines_append(uint32_t rom_list);          /* ROM 0x430E4: current lines + rom_list as the new current list; returns the address of the appended part (0 = out of memory) */
void     trigger_lines_set_u16(uint32_t addr, uint16_t value);   /* changes a word of an appended line */
void     trigger_lines_reset(void);                        /* forgets the arena (level start) */
#endif
