/* BHC3 block decoder: port of ROM bhc3_decompress (0x747C6). The game decompresses these blocks to RAM; sprite actors of type 8
 * (streamed_sprite_actor) then read their tile data from them. */
#ifndef BHC3_H
#define BHC3_H
#include <stdint.h>
#include <stddef.h>

/* Decodes the block at rom[off]. Returns the output length (header word 1) and stores it into out (capacity out_cap),
 * or 0 when the tag is wrong, the data is truncated or out_cap is too small. */
size_t bhc3_decompress(const uint8_t *rom, size_t rom_len, size_t off, uint8_t *out, size_t out_cap);
#endif
