/* Platform interface used by the game core.  The Mega Drive VDP is the "tile
 * console" the game talks to; platform code supplies a software VDP (src/vdp). */
#ifndef HW_H
#define HW_H
#include <stdint.h>

void     hw_vdp_ctrl(uint16_t w);       /* VDP control port write (16 bit) */
void     hw_vdp_data(uint16_t w);       /* VDP data port write (16 bit) */
uint8_t  hw_read_pad(int port);         /* active-low: b7 Start b6 A b5 C b4 B b3 R b2 L b1 D b0 U */
void     hw_audio_start(void);                          /* (re)load the sound driver (ROM 0x74546..: bus, reset, copy) */
void     hw_audio_send(const uint8_t *bytes, int count); /* command bytes into the sound driver's ring */
uint8_t  hw_audio_var(uint8_t index);                   /* a byte of the driver's variables (Z80 0x1B22+) */
void     hw_fatal(const char *msg);     /* unrecoverable error: report and terminate */
void     hw_set_hint_handler(void (*fn)(void)); /* horizontal interrupt (VDP reg 0 bit 4 + reg 10); NULL removes it */
void     hw_frame_done(void);           /* called after every processed vblank (present, pace, test hooks) */

static inline void hw_vdp_ctrl32(uint32_t v) { hw_vdp_ctrl((uint16_t)(v >> 16)); hw_vdp_ctrl((uint16_t)v); }
static inline void hw_vdp_data32(uint32_t v) { hw_vdp_data((uint16_t)(v >> 16)); hw_vdp_data((uint16_t)v); }

/* VDP command words */
#define VDP_REG(r, v)        ((uint16_t)(0x8000 | ((r) << 8) | ((v) & 0xFF)))
#define VDP_CMD_VRAM_W(a)    (0x40000000u | (((uint32_t)(a) & 0x3FFF) << 16) | (((uint32_t)(a) & 0xC000) >> 14))
#define VDP_CMD_CRAM_W(a)    (0xC0000000u | (((uint32_t)(a) & 0x3FFF) << 16) | (((uint32_t)(a) & 0xC000) >> 14))
#define VDP_CMD_VSRAM_W(a)   (0x40000010u | (((uint32_t)(a) & 0x3FFF) << 16))
#endif
