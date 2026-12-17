/* The streamed graphics blocks of the game (ROM 0x1F88 bhc3_load_job_start, 0x1FD2 its job, 0x201A bhc3_block_free).
 * A BHC3 block of the ROM is decompressed into RAM; its "virtual address range" is [block address, block address + decoded length), so the tile
 * sources of streamed sprite actors (type 8) that point into that range read the decoded bytes (see anim_tile_range_register). */
#ifndef BHC3_BLOCKS_H
#define BHC3_BLOCKS_H
#include <stdint.h>

/* Decodes the block at ROM address `block` and registers its range. The original does this in a background job and raises event bit 31 of the
 * requesting actor when it is done; the caller raises it (the decode here is immediate). A block that is already loaded is left alone. */
void bhc3_block_load(uint32_t block);
/* ROM 0x201A: drops the block from the range table and frees its memory; a block that is not loaded is ignored. */
void bhc3_block_free(uint32_t block);
#endif
