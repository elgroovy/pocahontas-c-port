#include "vram.h"
#include "game.h"

enum { MAX_BLOCKS = 128 };
typedef struct { uint16_t first, count; uint8_t is_free; } Block;
static Block blocks[MAX_BLOCKS];       /* ascending by address; the original kept them in a linked list of 14-byte nodes at a5-0x3E28 */
static unsigned n_blocks;

enum { MAX_ASSETS = 24 };
typedef struct { const void *source; int refs; uint16_t address; } AssetEntry;      /* refs counts references - 1, like the original word */
static AssetEntry assets[MAX_ASSETS];
static unsigned n_assets;

/* ROM 0x79A52 vram_blocks_init */
void vram_blocks_init(uint32_t table_rom) {
    n_blocks = 0; n_assets = 0;
    while (rom16(table_rom) != 0xFFFF && n_blocks < MAX_BLOCKS) {
        Block *b = &blocks[n_blocks++];
        b->first = rom16(table_rom); b->count = rom16(table_rom + 2); b->is_free = rom8(table_rom + 5) != 0;
        table_rom += 6;
    }
}

/* removes an entry of the block list */
static void erase_block(unsigned i) { for (; i + 1 < n_blocks; i++) blocks[i] = blocks[i + 1]; n_blocks--; }

/* ROM 0x79ACA vram_block_alloc */
int32_t vram_block_alloc(uint16_t bytes) {
    unsigned i;
    for (i = 0; i < n_blocks; i++) {
        Block *b = &blocks[i];
        if (!b->is_free || b->count < bytes) continue;
        if (b->count == bytes) { b->is_free = 0; return b->first; }
        if (n_blocks == MAX_BLOCKS) return VRAM_NONE;
        { unsigned k; for (k = n_blocks; k > i + 1; k--) blocks[k] = blocks[k - 1]; n_blocks++; }
        b = &blocks[i];
        blocks[i + 1].first = (uint16_t)(b->first + b->count - bytes);     /* the allocation takes the upper part of the block */
        blocks[i + 1].count = bytes; blocks[i + 1].is_free = 0;
        b->count = (uint16_t)(b->count - bytes);
        return blocks[i + 1].first;
    }
    return VRAM_NONE;
}

/* ROM 0x79B3C vram_block_free (+ 0x79B7C vram_block_merge) */
void vram_block_free(uint16_t address) {
    unsigned i;
    for (i = 0; i < n_blocks && blocks[i].first != address; i++) {}
    if (i == n_blocks) hw_fatal("vram_block_free: unknown block");
    blocks[i].is_free = 1;
    if (i + 1 < n_blocks && blocks[i + 1].is_free) { blocks[i].count = (uint16_t)(blocks[i].count + blocks[i + 1].count); erase_block(i + 1); }
    if (i > 0 && blocks[i - 1].is_free) { blocks[i - 1].count = (uint16_t)(blocks[i - 1].count + blocks[i].count); erase_block(i); }
}

/* ROM 0x79AA4 */
uint16_t vram_free_bytes(void) {
    unsigned i; uint16_t total = 0;
    for (i = 0; i < n_blocks; i++) if (blocks[i].is_free) total = (uint16_t)(total + blocks[i].count);
    return total;
}

/* ROM 0x79BD0 */
VramAsset vram_asset_acquire(const void *source, uint16_t bytes) {
    VramAsset r = { VRAM_NONE, 0 }; unsigned i; int32_t a;
    for (i = 0; i < n_assets; i++) if (assets[i].source == source) { assets[i].refs++; r.address = assets[i].address; r.already_loaded = 1; return r; }
    if (n_assets == MAX_ASSETS) return r;
    a = vram_block_alloc(bytes);
    if (a == VRAM_NONE) return r;
    assets[n_assets].source = source; assets[n_assets].refs = 0; assets[n_assets].address = (uint16_t)a; n_assets++;
    r.address = a; return r;
}

/* ROM 0x79C12 */
int vram_asset_release(uint16_t address) {
    unsigned i;
    for (i = 0; i < n_assets; i++) if (assets[i].address == address) {
        if (--assets[i].refs >= 0) return 0;
        vram_block_free(address);
        for (n_assets--; i < n_assets; i++) assets[i] = assets[i + 1];
        return 0;
    }
    return -1;
}
