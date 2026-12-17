/* Palette manager: shares the 4 CRAM lines between palette sets (ROM 0x74D12 .. 0x75038).
 * A palette set in ROM is a mask word (bit 15 = colour 0) followed by one colour word per set bit. Several sets may share a CRAM line when
 * the colours they use agree; every used colour is reference counted. Slots are indices into a 32-entry table of set pointers
 * (one table per level theme, ROM_PALETTE_TABLE_*). */
#ifndef PALETTE_H
#define PALETTE_H
#include <stdint.h>

enum { PALETTE_COLOURS = 64, PALETTE_SLOTS = 32, PALETTE_LINE_NONE = 0xFFFF };

extern uint16_t palette_display[PALETTE_COLOURS];   /* RAM 0xFF46F6 palette_ram_copy: DMA'd to CRAM every frame (faded/dimmed colours) */
extern uint16_t palette_line_colours[PALETTE_COLOURS]; /* a5-0x69F8: colours assigned to each CRAM line; palette sets only overwrite the colours they list */
extern uint16_t palette_shadow[PALETTE_COLOURS];    /* a5-0x388A palette_cram_shadow: the same colours at full brightness */

/* ROM 0x74D12: table_rom = ROM address of 32 set pointers, backdrop = colour 0 of line 0. Marks every slot unloaded. */
void     palette_mgr_init(uint32_t table_rom, uint16_t backdrop);
void     palette_refcount_clear(void);                              /* ROM 0x74D48 */
void     palette_slots_release_all(void);                           /* ROM 0x74D32 */
/* ROM 0x74D58: CRAM line code (line << 13) whose in-use colours agree best with the set, PALETTE_LINE_NONE when every line conflicts. */
uint16_t palette_find_line(uint32_t set_rom);
/* ROM 0x74DE4: copies the set's colours into the line and derives palette_shadow / palette_display (fade level and level-3 dimming). */
void     palette_set_write_line(uint32_t set_rom, uint16_t line_code);
/* ROM 0x74F54: acquires the set of slot; returns its line code (PALETTE_LINE_NONE if no line fits). skip_write leaves the CRAM data untouched. */
uint16_t palette_set_acquire(unsigned slot, int skip_write);
void     palette_set_release(unsigned slot);                        /* ROM 0x74FA6 */
uint16_t palette_set_acquire_direct(uint32_t set_rom, int skip_write);  /* ROM 0x74FE8: ad-hoc set without a slot */
void     palette_refcount_release_direct(uint32_t set_rom, uint16_t line_code);  /* ROM 0x75018 */
/* slot `dst` takes over the set of slot `src` (the underwater tint of the player); returns the set's ROM address */
uint32_t palette_slot_copy(unsigned dst, unsigned src);
/* Marks colours as taken (reference count 1, line colour 0xFFFF) so no palette set is placed on them (story screen: ROM 0xA2FA). */
void     palette_reserve(unsigned first, unsigned count);
void     palette_refcount_pin(unsigned colours);                   /* sets the reference count of the first colours to 1 (reserved; ROM 0x8D36 loop over a5-0x6A78) */
void     palette_clear(void);                                       /* ROM 0x1024: zeroes palette_shadow and CRAM */
#endif
