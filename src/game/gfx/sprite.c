#include "gfx/sprite.h"
#include "gfx/dma.h"
#include "game.h"
#include <string.h>

enum { SPRITE_LAYER_MAX = 64, SIZE_W_MASK = 0x0C, SIZE_H_HI_MASK = 0x70, ATTR_HFLIP = 0x800, ATTR_VFLIP = 0x1000 };

typedef struct SpriteLayer { uint16_t layer; uint16_t first; uint16_t last; } SpriteLayer;   /* sprite indices first..last */

static SpriteEntry sprites[SPRITE_MAX + 2];
static unsigned    n_sprites;
static SpriteLayer layers[SPRITE_LAYER_MAX + 1];
static unsigned    n_layers;               /* closed layers; layers[n_layers] is the open one */
static uint16_t    table_vram_addr;
static unsigned    sprite_limit = SPRITE_MAX;   /* -0x524A: entries the live frame may use; a frozen frame occupies the rest of the table */

/* VRAM address of the sprite table */
void sprite_table_set_vram_addr(uint16_t addr) { table_vram_addr = addr; }
/* the sprite attribute table being built */
const SpriteEntry *sprite_table(void) { return sprites; }
/* number of entries in it */
unsigned sprite_count(void) { return n_sprites; }

/* C only: debug aid for the backdrop colour */
void gfx_debug_flash(uint16_t colour) {
    if (!gs.debug_flash_enable) return;
    hw_vdp_ctrl(VDP_REG(0x0F, 2)); hw_vdp_ctrl32(VDP_CMD_CRAM_W(0)); hw_vdp_data(colour);
}

/* ROM 0x79512 */
void sprite_buffer_reset(void) {
    layers[0].layer = SPRITE_LAYER_DEFAULT; layers[0].first = 0; layers[0].last = 0;
    n_layers = 0; n_sprites = 0;
}

/* ROM 0x79280: same layer -> nothing; open layer still empty -> just retag it; else close it (last = count-1) and open a new one. */
void sprite_layer_begin(uint16_t layer) {
    SpriteLayer *cur = &layers[n_layers];
    if (cur->layer == layer) return;
    if (cur->first == n_sprites) { cur->layer = layer; return; }
    if (n_layers >= SPRITE_LAYER_MAX) return;
    cur->last = (uint16_t)(n_sprites - 1);
    n_layers++;
    layers[n_layers].layer = layer; layers[n_layers].first = (uint16_t)n_sprites;
}

/* appends one sprite of a frame */
static void put_sprite(int16_t y, uint16_t size_hi, uint16_t attr, int16_t x) {
    SpriteEntry *e = &sprites[n_sprites];
    e->y = (uint16_t)y; e->x = (uint16_t)x; e->attr = attr;
    n_sprites++;
    e->size_link = (uint16_t)((size_hi & 0xFF00) | (n_sprites & 0xFF));    /* link = index of the next sprite */
}

/* ROM 0x79378 */
void sprite_entry_append(uint16_t y, uint8_t size, uint16_t attr, uint16_t x) {
    if (n_sprites >= sprite_limit) return;
    put_sprite((int16_t)y, (uint16_t)(size << 8), attr, (int16_t)x);
}

/* ROM 0x760B6 (part loops at 0x7614C..0x76264) */
void sprite_emit_parts(uint32_t rec, int16_t x, int16_t y, uint16_t attr) {
    unsigned n = rom16(rec), room = sprite_limit - n_sprites, i;
    uint32_t p = rec + 8;
    int hflip = (attr & ATTR_HFLIP) != 0, vflip = (attr & ATTR_VFLIP) != 0;
    if (n > room) n = room;                                     /* the original clamps the part count to the free sprites */
    for (i = 0; i < n; i++, p += 4) {
        uint8_t size = rom8(p), tile = rom8(p + 1);
        int16_t dx = (int8_t)rom8(p + 2), dy = (int8_t)rom8(p + 3), ox, oy;
        if (hflip) x = (int16_t)(x - dx); else x = (int16_t)(x + dx);
        if (vflip) y = (int16_t)(y - dy); else y = (int16_t)(y + dy);
        ox = x; oy = y;
        if (hflip && vflip) {                                   /* ROM 0x7621C: table 0x76266 = -8 * width, -8 * height of the size nibble */
            ox = (int16_t)(x - 8 * (((size >> 2) & 3) + 1)); oy = (int16_t)(y - 8 * ((size & 3) + 1));
        } else if (hflip) ox = (int16_t)(x - 8 - 2 * (size & SIZE_W_MASK));              /* ROM 0x76164 */
        else if (vflip)   oy = (int16_t)(y - 8 - ((size & SIZE_H_HI_MASK) >> 1));        /* ROM 0x761DC: height from the high nibble */
        put_sprite(oy, (uint16_t)(size << 8), (uint16_t)(attr + tile), ox);
    }
}

static void layer_sort(void) {                                   /* ROM 0x792AC: exchange sort, higher layer first */
    unsigned i, j, count = n_layers + 1;
    for (i = 0; i + 1 < count; i++)
        for (j = i + 1; j < count; j++)
            if (layers[i].layer < layers[j].layer) { SpriteLayer t = layers[i]; layers[i] = layers[j]; layers[j] = t; }
}

/* ROM 0x792F0 */
void sprite_table_finalize(void) {
    unsigned g, count; int prev = -1; unsigned prev_last = 0; unsigned dummy_link = 0;
    SpriteLayer *open = &layers[n_layers];
    if (open->first != n_sprites) { open->last = (uint16_t)(n_sprites - 1); n_layers++; }
    layer_sort();
    count = n_layers;
    if (count == 0) { memset(&sprites[0], 0, sizeof sprites[0]); return; }
    for (g = 0; g < count; g++) {
        unsigned first = layers[g].first, last = layers[g].last;
        if (first == 0) {                                        /* the VDP starts at sprite 0: bring the first drawn sprite there */
            first = dummy_link;
            if (first != 0) {
                SpriteEntry t;
                if (last == 0) last = first;
                if (first == prev_last) prev = 0;
                t = sprites[0]; sprites[0] = sprites[first]; sprites[first] = t;
            }
        }
        if (prev < 0) dummy_link = first;
        else sprites[prev].size_link = (uint16_t)((sprites[prev].size_link & 0xFF00) | first);
        prev_last = last; prev = (int)last;
    }
    sprites[prev].size_link &= 0xFF00;                           /* end of chain */
}

static SpriteEntry frozen[SPRITE_MAX];            /* ROM staging area at -0x524A: the sprites of a frozen frame, at table index sprite_limit */

/* ROM 0x79534: the sprites of this frame stay on screen (behind the new ones) until the freeze is released */
void sprite_table_snapshot(void) {
    unsigned n, i;
    sprite_entry_append(0, 0, 0, 1);                            /* an off screen sprite, so the chain is never empty */
    sprite_table_finalize();
    n = n_sprites;
    sprite_limit = SPRITE_MAX - n;
    for (i = 0; i < n; i++) {                                   /* the frozen entries move to the end of the table, links with them */
        frozen[i] = sprites[i];
        if (frozen[i].size_link & 0xFF) frozen[i].size_link = (uint16_t)((frozen[i].size_link & 0xFF00) | (((frozen[i].size_link & 0xFF) + sprite_limit) & 0xFF));
    }
    sprite_buffer_reset();                                      /* ROM 0x79580: the frame's list starts again (it must not be finalized twice) */
    sprite_entry_append(0, 0, 0, 1);
    gs.snapshot_freeze = 0xFF;
}

/* ROM 0x7959E */
void sprite_table_dma_queue(void) {
    static uint16_t words[SPRITE_TABLE_WORDS];
    unsigned i, total;
    sprite_table_finalize();
    total = n_sprites;
    if (gs.snapshot_freeze) {                                   /* ROM 0x795A8: the end of the live chain leads into the frozen one. The ROM */
        unsigned tail = 0;                                      /* scans the entries in order for the end mark, it does not follow the links */
        while (tail < total && (sprites[tail].size_link & 0xFF)) tail++;
        sprites[tail].size_link = (uint16_t)((sprites[tail].size_link & 0xFF00) | (sprite_limit & 0xFF));
    }
    for (i = 0; i < SPRITE_MAX; i++) {
        SpriteEntry e = gs.snapshot_freeze && i >= sprite_limit ? frozen[i - sprite_limit]
                      : i < total || (i == 0 && gs.snapshot_freeze) ? sprites[i] : (SpriteEntry){ 0, 0, 0, 0 };
        words[i * 4] = e.y; words[i * 4 + 1] = e.size_link; words[i * 4 + 2] = e.attr; words[i * 4 + 3] = e.x;
    }
    dma_queue_add_words(DMA_VRAM, table_vram_addr, words, SPRITE_TABLE_WORDS);
    sprite_buffer_reset();
    if (gs.snapshot_pending) { gs.snapshot_freeze = 0; gs.snapshot_pending = 0; sprite_limit = SPRITE_MAX; }     /* ROM 0x79624..0x7963C */
}
