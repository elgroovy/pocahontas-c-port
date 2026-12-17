#include "dma.h"
#include "game.h"

enum { DMA_QUEUE_MAX = 256 };
typedef struct { DmaTarget target; uint16_t dest, words; const uint8_t *bytes; const uint16_t *native; } DmaEntry;
static DmaEntry queue[DMA_QUEUE_MAX];
static unsigned n_queued;
static uint16_t total_words;

/* ROM 0x794A4 dma_queue_reset */
void dma_queue_reset(void) { n_queued = 0; total_words = 0; }

/* appends an entry */
static void add(DmaTarget target, uint16_t dest, uint16_t words, const uint8_t *bytes, const uint16_t *native) {
    DmaEntry *e;
    if (n_queued == DMA_QUEUE_MAX) hw_fatal("dma queue full");
    e = &queue[n_queued++];
    e->target = target; e->dest = dest; e->words = words; e->bytes = bytes; e->native = native;
    total_words = (uint16_t)(total_words + words);
}
/* queues a transfer whose source is ROM bytes */
void dma_queue_add_bytes(DmaTarget t, uint16_t dest, const uint8_t *src, uint16_t words) { add(t, dest, words, src, 0); }
/* queues a transfer whose source is host words */
void dma_queue_add_words(DmaTarget t, uint16_t dest, const uint16_t *src, uint16_t words) { add(t, dest, words, 0, src); }
/* words queued for this frame */
uint16_t dma_queue_total_words(void) { return total_words; }

/* VDP write command for the target memory */
static uint32_t write_command(DmaTarget t, uint16_t addr) {
    switch (t) { case DMA_CRAM: return VDP_CMD_CRAM_W(addr); case DMA_VSRAM: return VDP_CMD_VSRAM_W(addr); default: return VDP_CMD_VRAM_W(addr); }
}

/* ROM 0x794AE dma_queue_flush */
void dma_queue_flush(void) {
    unsigned i, w;
    for (i = 0; i < n_queued; i++) {
        const DmaEntry *e = &queue[i];
        hw_vdp_ctrl(VDP_REG(15, 2));                       /* auto-increment 2 */
        hw_vdp_ctrl32(write_command(e->target, e->dest));
        for (w = 0; w < e->words; w++)
            hw_vdp_data(e->native ? e->native[w] : (uint16_t)((e->bytes[2 * w] << 8) | e->bytes[2 * w + 1]));
    }
    dma_queue_reset();
}
