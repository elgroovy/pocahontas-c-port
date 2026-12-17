/* SDL2 front end: window, keyboard -> pad, 60 Hz pacing, software VDP -> texture.
 *
 * Keys: arrows = d-pad, Z = A, X = B, C = C, Enter = Start, F11 = fullscreen, Esc = quit.
 * usage: pocahontas            (game data is embedded; an optional ROM path overrides it for debugging)
 */
#define SDL_MAIN_HANDLED
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "../game/game.h"
#include "../game/state.h"
#include "../vdp/vdp.h"
#include "../audio/audio.h"
#include "player/player.h"

static Vdp g_vdp;
static SDL_Window   *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture  *g_tex;
static int g_tex_w, g_tex_h;
static uint32_t g_pix[VDP_MAX_W * VDP_MAX_H];
static uint64_t g_next_tick;
static int g_fast;
/* test / debugging options: --shot FRAME FILE.ppm (write the frame, exit), --start-at FRAME (Start held from that frame), --frames-fast (no pacing) */
static int g_shot_frame = -1, g_start_at = -1, g_frame_no, g_pulse[8], g_pulses;     /* --pulse-start FRAME (up to 8): Start held for 3 frames */
static const char *g_shot_path;

void hw_vdp_ctrl(uint16_t w) { vdp_write_ctrl(&g_vdp, w); }
void hw_vdp_data(uint16_t w) { vdp_write_data(&g_vdp, w); }
/* ---- audio: the sound driver port and chip models (src/audio), rendered on SDL's audio thread ---- */
#define RATE 44100
static SDL_AudioDeviceID g_audio;

static void audio_cb(void *ud, Uint8 *stream, int len)
{
    (void)ud;
    audio_render((int16_t *)stream, len / 4);
}
static void audio_lock(void) { if (g_audio) SDL_LockAudioDevice(g_audio); }
static void audio_unlock(void) { if (g_audio) SDL_UnlockAudioDevice(g_audio); }

void hw_audio_start(void)
{
    audio_lock();
    audio_machine_init(g_rom, g_rom_len, RATE);
    audio_unlock();
}
void hw_audio_send(const uint8_t *bytes, int count)
{
    audio_lock();
    audio_send(bytes, count);
    audio_unlock();
}
uint8_t hw_audio_var(uint8_t index)
{
    uint8_t v;
    audio_lock();
    v = audio_var(index);
    audio_unlock();
    return v;
}

uint8_t hw_read_pad(int port)
{
    { int i; for (i = 0; i < g_pulses; i++) if (port == 0 && g_frame_no >= g_pulse[i] && g_frame_no < g_pulse[i] + 3) return 0x7F; }
    if (g_start_at >= 0) return (port == 0 && g_frame_no >= g_start_at) ? 0x7F : 0xFF;
    if (port != 0) return 0xFF;
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    uint8_t p = 0xFF;
    if (k[SDL_SCANCODE_UP])     p &= (uint8_t)~0x01;
    if (k[SDL_SCANCODE_DOWN])   p &= (uint8_t)~0x02;
    if (k[SDL_SCANCODE_LEFT])   p &= (uint8_t)~0x04;
    if (k[SDL_SCANCODE_RIGHT])  p &= (uint8_t)~0x08;
    if (k[SDL_SCANCODE_X])      p &= (uint8_t)~0x10;   /* B */
    if (k[SDL_SCANCODE_C])      p &= (uint8_t)~0x20;   /* C */
    if (k[SDL_SCANCODE_Z])      p &= (uint8_t)~0x40;   /* A */
    if (k[SDL_SCANCODE_RETURN]) p &= (uint8_t)~0x80;   /* Start */
    return p;
}

void hw_fatal(const char *msg)
{
    fprintf(stderr, "fatal: %s\n", msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pocahontas", msg, g_win);
    exit(3);
}

static void (*g_hint)(void);
static void hint_thunk(void *ctx) { (void)ctx; if (g_hint) g_hint(); }
void hw_set_hint_handler(void (*fn)(void)) { g_hint = fn; }

/* C only: F12 writes what is on screen for bug reports: dump/dumpN.ppm and dump/dumpN.bin (VRAM, CRAM, VSRAM, VDP registers, camera and
 * player position). The folder holds ROM graphics and stays out of the repository. */
static void debug_dump(void)
{
    static int n;
    char name[64]; FILE *o; int i, w = vdp_width(&g_vdp), h = vdp_height(&g_vdp);
    int32_t where[4] = { gs.camera_x, gs.camera_y, 0, 0 };
    if (player.object) { where[2] = player.object->x >> 16; where[3] = player.object->y >> 16; }
    snprintf(name, sizeof name, "dump%d.ppm", n);
    vdp_render(&g_vdp, g_pix);
    if ((o = fopen(name, "wb")) != NULL) {
        fprintf(o, "P6\n%d %d\n255\n", w, h);
        for (i = 0; i < w * h; i++) { fputc((g_pix[i] >> 16) & 255, o); fputc((g_pix[i] >> 8) & 255, o); fputc(g_pix[i] & 255, o); }
        fclose(o);
    }
    snprintf(name, sizeof name, "dump%d.bin", n);
    if ((o = fopen(name, "wb")) != NULL) {
        fwrite(g_vdp.vram, 1, sizeof g_vdp.vram, o); fwrite(g_vdp.cram, 2, 64, o); fwrite(g_vdp.vsram, 2, 40, o); fwrite(g_vdp.reg, 1, 32, o);
        fwrite(where, 4, 4, o);
        fclose(o);
        printf("wrote dump%d.ppm and dump%d.bin\n", n, n); fflush(stdout);
    }
    n++;
}

static uint16_t dma_rd(void *ctx, uint32_t a) { (void)ctx; return state_bus_read16(a); }

void hw_frame_done(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) exit(0);
        if (e.type == SDL_KEYDOWN) {
            if (e.key.keysym.sym == SDLK_ESCAPE) exit(0);
            if (e.key.keysym.sym == SDLK_F12) debug_dump();
            if (e.key.keysym.sym == SDLK_F11) {
                Uint32 f = SDL_GetWindowFlags(g_win);
                SDL_SetWindowFullscreen(g_win, (f & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            }
            if (e.key.keysym.sym == SDLK_TAB) g_fast = 1;
        }
        if (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_TAB) g_fast = 0;
    }
    int w = vdp_width(&g_vdp), h = vdp_height(&g_vdp);
    if (g_frame_no++ == g_shot_frame) {
        FILE *o = fopen(g_shot_path, "wb"); int i;
        vdp_render(&g_vdp, g_pix);
        if (o) { fprintf(o, "P6\n%d %d\n255\n", w, h); for (i = 0; i < w * h; i++) { fputc((g_pix[i] >> 16) & 255, o); fputc((g_pix[i] >> 8) & 255, o); fputc(g_pix[i] & 255, o); } fclose(o); }
        exit(0);
    }
    if (!g_tex || w != g_tex_w || h != g_tex_h) {
        if (g_tex) SDL_DestroyTexture(g_tex);
        g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        g_tex_w = w; g_tex_h = h;
        SDL_RenderSetLogicalSize(g_ren, w, h);
    }
    vdp_render(&g_vdp, g_pix);
    SDL_UpdateTexture(g_tex, NULL, g_pix, w * 4);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
    SDL_RenderPresent(g_ren);

    /* pace to 60 frames per second (Tab = fast forward) */
    uint64_t freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    if (!g_fast) {
        if (g_next_tick == 0 || now > g_next_tick + freq / 10) g_next_tick = now;
        g_next_tick += freq / 60;
        while ((now = SDL_GetPerformanceCounter()) < g_next_tick) {
            uint64_t left_ms = (g_next_tick - now) * 1000 / freq;
            if (left_ms > 1) SDL_Delay((Uint32)(left_ms - 1));
        }
    } else g_next_tick = 0;
}

int main(int argc, char **argv)
{
    {   /* ROM: argv[1], else gen/rom.bin (written by tools/extract_rom.py) */
        const char *path = argc > 1 ? argv[1] : "gen/rom.bin";
        FILE *f = fopen(path, "rb");
        if (!f) { fprintf(stderr, "cannot open ROM '%s' (run tools/extract_rom.py)\n", path); return 1; }
        uint8_t *rom = malloc(0x400000);
        g_rom_len = fread(rom, 1, 0x400000, f); fclose(f); g_rom = rom;
    }

    { int i; for (i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 2 < argc) { g_shot_frame = atoi(argv[i + 1]); g_shot_path = argv[i + 2]; i += 2; g_fast = 1; }
        else if (!strcmp(argv[i], "--pulse-start") && i + 1 < argc && g_pulses < 8) { g_pulse[g_pulses++] = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--start-at") && i + 1 < argc) { g_start_at = atoi(argv[++i]); }
    } }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    g_win = SDL_CreateWindow("Pocahontas", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 672, SDL_WINDOW_RESIZABLE);
    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC * 0);
    if (!g_ren) g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_SOFTWARE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    { SDL_AudioSpec want; SDL_zero(want); want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
      g_audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
      if (g_audio) SDL_PauseAudioDevice(g_audio, 0); }
    vdp_init(&g_vdp); g_vdp.dma_read = dma_rd; g_vdp.hint_cb = hint_thunk;
    game_main();
    return 0;
}
