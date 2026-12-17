/* Boot infrastructure: screen_setup, frame loop, fade system. Needs gen/rom.bin for the palette tables only indirectly. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "core/main_loop.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "states/states.h"

const uint8_t *g_rom; size_t g_rom_len;
static int frames;
void hw_vdp_ctrl(uint16_t w) { (void)w; }
void hw_vdp_data(uint16_t w) { (void)w; }
static int start_from_frame = -1;
uint8_t hw_read_pad(int port) { (void)port; return (port == 0 && start_from_frame >= 0 && frames >= start_from_frame) ? 0x7F : 0xFF; }
void hw_audio_start(void) {} void hw_audio_send(const uint8_t *b, int n) { (void)b; (void)n; } uint8_t hw_audio_var(uint8_t i) { (void)i; return 0; }
void hw_fatal(const char *m) { puts(m); exit(2); }
void hw_set_hint_handler(void (*fn)(void)) { (void)fn; }
void hw_frame_done(void) { frames++; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    int i;
    FILE *f = fopen("gen/rom.bin", "rb"); long n; uint8_t *rom;
    if (!f) { puts("gen/rom.bin missing"); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f); g_rom = rom; g_rom_len = (size_t)n;
    game_init();
    CHECK(gs.game_state_fn != 0);
    for (i = 0; i < 4; i++) frame_update_once();
    CHECK(frames == 4);
    fade_reset();
    CHECK(fade_finished(FADE_TO_BLACK));
    /* the Sega logo runs on its own timers into the next state */
    frames = 0; game_init();
    CHECK(gs.game_state_fn == state_startup);
    game_run_frame_of_state();
    CHECK(gs.game_state_fn == state_title_screen);
    printf("logo ran %d frames without input\n", frames);
    CHECK(frames > 500 && frames < 1500);
    /* pressing Start after the first hold skips the waits */
    { int slow = frames; frames = 0; start_from_frame = 300; game_init(); game_run_frame_of_state(); CHECK(gs.game_state_fn == state_title_screen); CHECK(frames < slow); printf("with Start: %d frames\n", frames); }
    if (failures) { printf("%d boot tests FAILED\n", failures); return 1; }
    puts("boot tests ok");
    return 0;
}
