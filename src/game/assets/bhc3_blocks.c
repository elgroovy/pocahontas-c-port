#include "assets/bhc3_blocks.h"
#include <stdlib.h>
#include "assets/bhc3.h"
#include "object/anim.h"
#include "game.h"

enum { BLOCKS_MAX = 8, HEADER_LENGTH = 4 };
typedef struct { uint32_t rom; uint8_t *buf; } Loaded;
static Loaded loaded[BLOCKS_MAX];

/* ROM 0x1FD2: loads a BHC3 block once and registers its ROM range for the tile sources */
void bhc3_block_load(uint32_t block) {
    unsigned i; uint32_t len; uint8_t *buf;
    for (i = 0; i < BLOCKS_MAX; i++) if (loaded[i].buf && loaded[i].rom == block) return;
    for (i = 0; i < BLOCKS_MAX && loaded[i].buf; i++) {}
    if (i == BLOCKS_MAX) hw_fatal("bhc3_block_load: table full");
    len = rom32(block + HEADER_LENGTH);
    buf = malloc(len);
    if (!buf || !bhc3_decompress(g_rom, g_rom_len, block, buf, len)) hw_fatal("bhc3_block_load: block does not decode");
    loaded[i].rom = block; loaded[i].buf = buf;
    anim_tile_range_register(block, block + len, buf);
}

/* ROM 0x201A: drops the block from the range table and frees its memory; a block that is not loaded is ignored. */
void bhc3_block_free(uint32_t block) {
    unsigned i;
    for (i = 0; i < BLOCKS_MAX; i++) {
        if (loaded[i].buf && loaded[i].rom == block) {
            anim_tile_range_unregister(block);
            free(loaded[i].buf); loaded[i].buf = 0;
            return;
        }
    }
}
