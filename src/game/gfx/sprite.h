/* Sprite table builder (ROM 0x79280 sprite_layer_begin .. 0x7959E sprite_table_dma_queue, part loops of 0x760B6 sprite_emit_frame).
 * Sprites are appended to a 80-entry buffer in VDP format while the object lists run. Objects announce their layer first; at the end of the
 * frame the layers are sorted (higher layer = drawn first = in front) and the VDP link chain is rebuilt, then the table is queued for DMA. */
#ifndef SPRITE_H
#define SPRITE_H
#include <stdint.h>

enum { SPRITE_MAX = 80, SPRITE_LAYER_DEFAULT = 0x80, SPRITE_TABLE_WORDS = SPRITE_MAX * 4 };

typedef struct SpriteEntry {    /* the VDP's 8-byte sprite attribute entry (native words here) */
    uint16_t y;                 /* +0x80 biased */
    uint16_t size_link;         /* size byte << 8 | link to the next sprite */
    uint16_t attr;              /* priority, palette, flips, tile index */
    uint16_t x;                 /* +0x80 biased */
} SpriteEntry;

/* ROM 0x79512 sprite_buffer_reset: empties the buffer and layer list for a new frame. */
void     sprite_buffer_reset(void);
/* ROM 0x79280 sprite_layer_begin: sprites emitted from now on belong to the layer. */
void     sprite_layer_begin(uint16_t layer);
unsigned sprite_count(void);                                 /* RAM -0x54D0 */
/* ROM 0x79378 sprite_entry_append: one ready-made sprite (ignored when the buffer is full). */
void     sprite_entry_append(uint16_t y, uint8_t size, uint16_t attr, uint16_t x);

/* Part loops of ROM 0x760B6 sprite_emit_frame. rec = ROM address of a frame record (+0 part count, parts of 4 bytes from +8),
 * x/y = screen position (already biased by 0x80 and the camera) of the frame origin, attr = base attribute word incl. the h-flip (0x800) and
 * v-flip (0x1000) bits. Part x/y bytes are cumulative deltas; flipped axes mirror each part around the origin. */
void     sprite_emit_parts(uint32_t rec, int16_t x, int16_t y, uint16_t attr);

/* ROM 0x792F0 sprite_table_finalize: sorts the layers and links the sprites into one chain in layer order. */
void     sprite_table_finalize(void);
/* ROM 0x79534 sprite_table_snapshot: freezes the sprites of this frame (gs.snapshot_freeze); gs.snapshot_pending = 1 releases them after the next table. */
void     sprite_table_snapshot(void);
/* ROM 0x7959E sprite_table_dma_queue: finalize, queue the table for VRAM, reset the buffer. */
void     sprite_table_dma_queue(void);
void     sprite_table_set_vram_addr(uint16_t addr);          /* RAM -0x56C4 */
const SpriteEntry *sprite_table(void);                       /* the buffer (tests) */

/* Debug profiler (RAM -0x6853): paints CRAM colour 0 at stages of a frame when enabled. */
void     gfx_debug_flash(uint16_t colour);
#endif
