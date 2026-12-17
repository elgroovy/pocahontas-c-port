/* VDP transfer queue (ROM 0x794AE dma_queue_flush, 0x794A4 dma_queue_reset, queue builders at 0x75E0E/0x75E7C/0x7959E ...).
 * The original queued prebuilt VDP register writes and let the VDP DMA from the 68000 bus. Here an entry keeps a HOST pointer to the
 * source words and the flush streams them through the VDP data port: same result in VRAM/CRAM/VSRAM, no bus addresses needed. */
#ifndef DMA_H
#define DMA_H
#include <stdint.h>

typedef enum { DMA_VRAM, DMA_CRAM, DMA_VSRAM } DmaTarget;

void     dma_queue_reset(void);
/* Queues words 16-bit words from big-endian byte data (ROM tiles, or a RAM buffer kept in big-endian order) to dest_addr (byte address in the target). */
void     dma_queue_add_bytes(DmaTarget target, uint16_t dest_addr, const uint8_t *src_be, uint16_t words);
/* Same for a native uint16_t buffer (palette_display, scroll tables). The buffer is read at flush time, like the original reading RAM when the DMA ran. */
void     dma_queue_add_words(DmaTarget target, uint16_t dest_addr, const uint16_t *src, uint16_t words);
void     dma_queue_flush(void);                  /* plays back every entry, then resets the queue */
uint16_t dma_queue_total_words(void);            /* RAM -0x5248: words queued since the last reset (used for the per-frame budget) */
#endif
