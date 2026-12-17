#include "audio_ctl.h"
#include <stdlib.h>
#include <string.h>
#include "core/main_loop.h"
#include "core/dlist.h"
#include "core/frame_task.h"
#include "core/heap.h"
#include "core/random.h"
#include "core/worker.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "input/pad.h"
#include "object/types/types.h"
#include "object/scripts/scripts.h"
#include "states/states.h"
#include "game.h"

enum {
    ROM_VRAM_MAP = 0x1E6C, ROM_VDP_LAYOUT = 0x1E92,
    VDP_REG1_DISPLAY_OFF = 0x8134, VDP_REG1_DISPLAY_ON = 0x8174, PAD_REPEAT_PERIOD = 8,
    FLASH_NONE = 0x000, FLASH_WORKER = 0xF0F, FLASH_DONE = 0xFFF, TICKS_PER_SECOND = 60, SECONDS_PER_MINUTE = 60
};

static int warm_start_done;

/* ROM 0xD32 */
void game_init(void) {
    object_types_register_all();
    objscripts_register_all();
    worker_init();
    gs.vblank_divider = 1; gs.vblank_divider_shown = gs.vblank_divider;
    gs.boot_unused_flag_5 = 0xFF; gs.boot_unused_flag_4 = 0xFF; gs.boot_unused_flag_3 = 0; gs.boot_unused_flag_2 = 0; gs.demo_mode = 0; gs.music_track = 0; gs.sound_disabled = 0;
    if (!warm_start_done) {                                 /* the original compares RAM against 'Carl' to tell a cold start from a reset */
        warm_start_done = 1;
        gs.hints_enabled = gs.sfx_enabled = gs.music_enabled = 0xFF;
        gs.boot_unused_flag_1 = gs.menu_option = gs.sound_test_index = gs.menu_on_options = gs.death_zones_off = gs.glide_charges = gs.demo_index = 0;
    }
    palette_clear();
    gs.game_state_fn = state_startup;
    audio_init();                                            /* ROM 0xDB2..0xDCA */
    if (getenv("POCA_STATE") && !strcmp(getenv("POCA_STATE"), "level1")) gs.game_state_fn = state_level1;   /* debugging aid */
}

/* ROM 0xEF6 */
void screen_setup(void) {
    unsigned i;
    hw_vdp_ctrl(VDP_REG1_DISPLAY_OFF);
    random_seed_init();
    dma_queue_reset();
    vram_blocks_init(ROM_VRAM_MAP);
    plane_layout_set_rom(ROM_VDP_LAYOUT);
    frame_task_reset();
    heap_reset();
    fade_reset();                                            /* ROM 0x7A03C */
    pad_init(PAD_REPEAT_PERIOD);
    vdp_vram_clear();
    vdp_vsram_clear();
    worker_init();
    gs.plane_swap = 0;
    plane_reset_scroll();
    for (i = 0; i < PLANE_COUNT - 1; i++) planes[i].tag = 0xFFFF;
    gs.scroll_override = 0; gs.scroll_override_data = 0;
    hw_vdp_ctrl(VDP_REG1_DISPLAY_ON);
}

/* ROM 0xDE8 loop body */
void frame_update_once(void) {
    gfx_debug_flash(FLASH_NONE);
    worker_yield();
    gfx_debug_flash(FLASH_WORKER);
    scroll_registers_update();
    dma_queue_flush();
    hw_frame_done();                                         /* the vertical blank: everything queued so far is on screen after this */
    pad_poll_all();
    dma_queue_add_words(DMA_CRAM, 0, palette_display, PALETTE_COLOURS);
    frame_task_run_all();
    sprite_table_dma_queue();
    gfx_debug_flash(FLASH_DONE);
    if (gs.timer_frame_in_second-- == 0) {
        gs.timer_frame_in_second = TICKS_PER_SECOND;
        if (gs.timer_second_in_minute-- == 0) { gs.timer_second_in_minute = SECONDS_PER_MINUTE; gs.timer_minutes_elapsed++; }
    }
}

/* ROM 0xDE8: frames until gs.frame_loop_done */
void frame_update_loop(void) {
    gs.frame_loop_done = 0;
    do frame_update_once(); while (!gs.frame_loop_done);
}

/* one pass of the main loop: screen setup, then the current game state */
void game_run_frame_of_state(void) {
    screen_setup();
    gs.vblank_divider_shown = gs.vblank_divider;
    gs.game_state_fn();
    frame_update_loop();
}

/* entry: initialises the game, then runs the main loop */
void game_main(void) {
    game_init();
    for (;;) game_run_frame_of_state();
}
