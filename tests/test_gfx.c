/* Tests of src/game/gfx against behaviour derived from the ROM code (palette manager). Needs gen/rom.bin. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "gfx/palette.h"
#include "gfx/vram.h"
#include "gfx/dma.h"

const uint8_t *g_rom; size_t g_rom_len;
static uint16_t ctrl_log[16], data_log[16]; static int n_ctrl, n_data;
void hw_vdp_ctrl(uint16_t w) { if (n_ctrl < 16) ctrl_log[n_ctrl++] = w; }
void hw_vdp_data(uint16_t w) { if (n_data < 16) data_log[n_data++] = w; }
uint8_t hw_read_pad(int port) { (void)port; return 0xFF; }
void hw_audio_start(void) {} void hw_audio_send(const uint8_t *b, int n) { (void)b; (void)n; } uint8_t hw_audio_var(uint8_t i) { (void)i; return 0; }
void hw_fatal(const char *m) { puts(m); exit(2); }
void hw_frame_done(void) {}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void test_palette(void) {
    uint16_t a, b, c;
    palette_mgr_init(ROM_PALETTE_TABLE_0, 0);
    /* all refcounts zero: every line scores 0 and ties go to the later line, so the first set lands on line 3 */
    a = palette_set_acquire(1, 0); CHECK(a == 0x6000);
    CHECK(palette_display[3 * 16 + 1] == rom16(rom32(ROM_PALETTE_TABLE_0 + 4) + 2));     /* first colour of the set is written to line 3 */
    /* slot 4 uses the same set as slot 1: its colours agree with the used ones on line 3 */
    b = palette_set_acquire(4, 0); CHECK(b == 0x6000);
    c = palette_set_acquire(1, 0); CHECK(c == 0x6000);                                    /* already loaded: same line */
    palette_set_release(1); palette_set_release(1); palette_set_release(4);
    /* everything released: the next acquire starts over (line 3 again) */
    CHECK(palette_set_acquire(1, 0) == 0x6000);
    palette_set_release(1);
}
static void test_vram(void) {
    int32_t a, b, c; uint16_t total;
    vram_blocks_init(0x1E6C);                      /* ROM VRAM map: free areas 0x0020+0xBFE0, 0xD280+0x0D80, 0xF020+0x0FE0 */
    total = vram_free_bytes(); CHECK(total == (uint16_t)(0xBFE0 + 0x0D80 + 0x0FE0));
    a = vram_block_alloc(0x80);                    /* taken from the HIGH end of the first free block */
    CHECK(a == 0x20 + 0xBFE0 - 0x80);
    b = vram_block_alloc(0x100); CHECK(b == a - 0x100);
    CHECK(vram_free_bytes() == (uint16_t)(total - 0x180));
    vram_block_free((uint16_t)a); vram_block_free((uint16_t)b);      /* neighbours merge back into one block */
    CHECK(vram_free_bytes() == total);
    c = vram_block_alloc(0xBFE0); CHECK(c == 0x20);                  /* the whole first block is available again */
    CHECK(vram_block_alloc(0xBFE0) == VRAM_NONE || vram_free_bytes() < 0xBFE0 + 0x0D80 + 0x0FE0);
}
static void test_dma(void) {
    static const uint8_t be[4] = { 0x12, 0x34, 0xAB, 0xCD }; static const uint16_t nat[1] = { 0x0EEE };
    n_ctrl = n_data = 0; dma_queue_reset();
    dma_queue_add_bytes(DMA_VRAM, 0x0040, be, 2); dma_queue_add_words(DMA_CRAM, 0x0000, nat, 1);
    CHECK(dma_queue_total_words() == 3);
    dma_queue_flush();
    CHECK(n_data == 3 && data_log[0] == 0x1234 && data_log[1] == 0xABCD && data_log[2] == 0x0EEE);
    CHECK(n_ctrl == 6 && ctrl_log[0] == 0x8F02 && ctrl_log[1] == 0x4040 && ctrl_log[2] == 0x0000);   /* VRAM write to 0x0040 */
    CHECK(ctrl_log[3] == 0x8F02 && ctrl_log[4] == 0xC000);                                           /* CRAM write to 0 */
    CHECK(dma_queue_total_words() == 0);
}
int main(void) {
    FILE *f = fopen("gen/rom.bin", "rb"); long n; uint8_t *rom;
    if (!f) { puts("gen/rom.bin missing"); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f); g_rom = rom; g_rom_len = (size_t)n;
    test_palette(); test_vram(); test_dma();
    printf(failures ? "%d failures\n" : "gfx tests ok\n", failures); return failures != 0;
}
