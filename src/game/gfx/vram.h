/* VRAM block allocator (addresses and sizes in bytes; 32 bytes = 1 tile) (ROM 0x79A52 init, 0x79ACA alloc, 0x79B3C free, 0x79B7C merge, 0x79AA4 free total).
 * VRAM space is handed out first-fit from an ordered list of blocks (the initial table is the VRAM map: ROM 0x1E6C); an allocation is carved from the HIGH end of the free block. */
#ifndef VRAM_H
#define VRAM_H
#include <stdint.h>

#define VRAM_NONE (-1)

/* ROM 0x79A52: table_rom = entries {u16 address, u16 byte size, u8 unused, u8 free flag} ended by address 0xFFFF. */
void    vram_blocks_init(uint32_t table_rom);
int32_t vram_block_alloc(uint16_t bytes);      /* VRAM byte address, VRAM_NONE when no free block is large enough */
void    vram_block_free(uint16_t address);  /* merges with free neighbours; fatal error for an unknown block, as the original traps */
uint16_t vram_free_bytes(void);                /* ROM 0x79AA4: total bytes in free blocks */

/* Resident asset table (ROM 0x79BD0 acquire, 0x79C12 release; RAM -0x3B6C, 8 bytes per entry): tile data uploaded from a source (identified by its
 * address) stays in VRAM and is shared by reference count. Cleared by vram_blocks_init (ROM 0x79A52). */
typedef struct { int32_t address; int already_loaded; } VramAsset;
/* address = VRAM_NONE when no VRAM is free. already_loaded: the same source was acquired before, nothing must be uploaded. */
VramAsset vram_asset_acquire(const void *source, uint16_t bytes);
int       vram_asset_release(uint16_t address);   /* drops one reference, frees the block with the last one; -1 when the address is unknown */
#endif
