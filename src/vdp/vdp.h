/* Software Mega Drive VDP model (shared by the reference oracle and the port).
 * Only what the games ported so far need: VRAM/CRAM/VSRAM, register file, command/data
 * ports, 68k->VDP DMA, and a scanline renderer (2 planes + sprites). C99. */
#ifndef VDP_H
#define VDP_H
#include <stdint.h>
#include <stddef.h>

#define VDP_MAX_W 320
#define VDP_MAX_H 240

typedef uint16_t (*vdp_dma_read_fn)(void *ctx, uint32_t addr);

typedef struct Vdp {
    uint8_t  vram[0x10000];
    uint16_t cram[64];
    uint16_t vsram[40];
    uint8_t  reg[32];
    uint32_t addr;          /* current VRAM/CRAM/VSRAM address */
    uint8_t  code;          /* command code (low 6 bits) */
    int      pending;       /* first half of control long received */
    uint16_t first;
    int      dma_fill_pending;
    uint16_t status;
    vdp_dma_read_fn dma_read; void *dma_ctx;
    uint16_t read_buf;
    void (*hint_cb)(void *ctx); void *hint_ctx;   /* horizontal interrupt handler (reg 0 bit 4 enables, reg 10 = line counter reload) */
} Vdp;

void     vdp_init(Vdp *v);
void     vdp_write_ctrl(Vdp *v, uint16_t w);
void     vdp_write_data(Vdp *v, uint16_t w);

int  vdp_width(const Vdp *v);   /* 256 or 320 */
int  vdp_height(const Vdp *v);  /* 224 or 240 */
/* Renders the whole frame into rgba[width*height], 0xAARRGGBB. */
void vdp_render(const Vdp *v, uint32_t *rgba);
uint32_t vdp_color(uint16_t cram_word);
#endif
