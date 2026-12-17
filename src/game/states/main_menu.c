/* Main menu (ROM 0x980C state; the work happens in a frame task, 0x982E..0x9E90): START GAME / OPTIONS on a scrolling picture; OPTIONS opens
 * PASSWORD, CREDITS, HINTS / MUSIC / SFX switches and a sound test. The cursor sprite is an object (object/scripts/menu_scripts.c) that
 * reads gs.menu_option (option line) and gs.menu_on_options (0 = START GAME, 0xFF = OPTIONS).
 * Flags: menu_cursor_ready menu ready (set by the cursor), options_page_shown options page shown, hints_enabled hints, music_enabled music, sfx_enabled sfx,
 * sound_test_index sound test number (0..0x3F), menu_option selected option line (0 PASSWORD, 1 HINTS, 2 MUSIC, 3 SFX, 4 SOUND TEST, 5 CREDITS). */
#include "states/states.h"
#include "assets/form.h"
#include "audio_ctl.h"
#include "core/frame_task.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "input/pad.h"
#include "object/world.h"
#include "text/text.h"
#include "game.h"
#include <string.h>

enum {
    ROM_PALETTE_TABLE = 0x267166, ROM_MENU_PALETTE = 0x267250, ROM_FORM_BACKGROUND = 0x251322, ROM_FORM_FOREGROUND = 0x24B52C, ROM_TPL_MENU = 0xA0F4,
    ROM_SOUND_TEST_TABLE = 0x9B22, SOUND_TEST_ENTRIES = 0x40, MENU_PRIORITY = 0x8000, IDLE_FRAMES = 0x4B0,
    FADE_ALL = 0x40, FADE_LINES_0_2 = 0x30, LINE3_OFFSET = 0x60, SCROLL_SPEED = 0x4000, TEXT_CLEAR_VRAM = 0xE780, TEXT_CLEAR_LONGS = 0x140,
    HINT_COUNTER = 0x74, VDP_REG0_HINT_ON = 0x8014, VDP_REG0_HINT_OFF = 0x8004, VDP_REG10_COUNTER = 0x8A00,
    FADE_LEVEL_MENU = 0xE, BUTTON_START = 0x80, BUTTON_ABC = 0x70, DIR_LEFT = 0x04, DIR_RIGHT = 0x08, OPTION_COUNT = 6,
    OPT_PASSWORD = 0, OPT_HINTS = 1, OPT_MUSIC = 2, OPT_SFX = 3, OPT_SOUND_TEST = 4, OPT_CREDITS = 5, SOUND_TEST_X = 0x10, SOUND_TEST_Y = 0x15
};

static const char *const STR_ON = "ON ", *const STR_OFF = "OFF";

static void task_menu_scroll(FrameTask *t);
static void task_leave_state(FrameTask *t);
static void task_start_game(FrameTask *t);
static void task_start_game_next(FrameTask *t);

/* ROM 0x9A24: horizontal interrupt - the lower part of plane B (the text) does not scroll */
static void menu_hint(void) {
    hw_vdp_ctrl(0x8F00);
    hw_vdp_ctrl32(VDP_CMD_VRAM_W(0xF002));          /* hscroll table entry of plane B, line 0 */
    hw_vdp_data(0);
}

/* blanks the text rows at VRAM 0xE780 */
static void clear_text_area(void) {
    unsigned i;
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(TEXT_CLEAR_VRAM));
    for (i = 0; i < TEXT_CLEAR_LONGS * 2; i++) hw_vdp_data(0);
}

/* name of a sound test entry */
static const char *sound_test_name(unsigned index) { return (const char *)g_rom + ROM_SOUND_TEST_TABLE + rom16(ROM_SOUND_TEST_TABLE + index * 4); }
/* track id of a sound test entry */
static uint8_t sound_test_track(unsigned index) { return (uint8_t)rom16(ROM_SOUND_TEST_TABLE + index * 4 + 2); }

/* ROM 0xA040: the dynamic parts of the options page */
static void draw_option_values(void) {
    text_draw_plane_b(0xA, 0x12, gs.hints_enabled ? STR_ON : STR_OFF);
    text_draw_plane_b(0x15, 0x12, gs.music_enabled ? STR_ON : STR_OFF);
    text_draw_plane_b(0x1E, 0x12, gs.sfx_enabled ? STR_ON : STR_OFF);
    if (gs.sound_test_index >= SOUND_TEST_ENTRIES) gs.sound_test_index = gs.sound_test_index == 0xFF ? SOUND_TEST_ENTRIES - 1 : 0;
    text_draw_plane_b(SOUND_TEST_X, SOUND_TEST_Y, sound_test_name(gs.sound_test_index));
}

/* ROM 0x9F08: START GAME / OPTIONS */
static void show_main_page(void) {
    clear_text_area();
    text_draw_plane_b(0xF, 0xF, "START GAME");
    text_draw_plane_b(0xF, 0x12, "OPTIONS");
    gs.options_page_shown = 0;
}
/* ROM 0x9F8C: the options page */
static void show_options_page(void) {
    clear_text_area();
    text_draw_plane_b(8, 0xF, "PASSWORD   CREDITS");
    text_draw_plane_b(4, 0x12, "HINTS      MUSIC      SFX    ");
    text_draw_plane_b(4, 0x15, "SOUND TEST:");
    draw_option_values();
    gs.options_page_shown = 0xFF;
}

/* ROM 0x9E7A */
static void toggle_option(uint8_t *flag) { *flag = *flag ? 0 : 0xFF; draw_option_values(); }

/* starts the fade to black and sets the state that follows it */
static void begin_fade_out(FrameTask *t, FrameTaskFn next, unsigned delay) {
    t->fn = next;
    fade_start(FADE_TO_BLACK, NULL, 0, FADE_ALL, delay);
}

/* ROM 0x9DBA: leaves the state once the screen is black */
static void task_leave_state(FrameTask *t) {
    (void)t;
    if (!fade_finished(FADE_TO_BLACK)) return;
    hw_vdp_ctrl(VDP_REG0_HINT_OFF);
    hw_set_hint_handler(NULL);
    gs.frame_loop_done = 0xFF;
}

/* ROM 0x9DCC -> 0x9ECC -> 0x9EDC: START GAME */
static void task_start_game(FrameTask *t) {
    if (!fade_finished(FADE_TO_BLACK)) return;
    gs.lives = 5;
    t->fn = task_start_game_next;
}
/* ROM 0x9EE0: stops the music and leaves for the story screen (0xA2CE) */
static void task_start_game_next(FrameTask *t) {
    gs.checkpoint_level = 0xFF;
    audio_stop_all();
    gs.game_state_fn = state_story;
    hw_vdp_ctrl(VDP_REG0_HINT_OFF);
    hw_set_hint_handler(NULL);
    gs.frame_loop_done = 0xFF;
    frame_task_unregister(t);
}

/* ROM 0x9DD6: input on the options page */
static void options_page_input(FrameTask *t) {
    uint16_t pressed = pad[0].pressed;
    if (!(pressed & BUTTON_ABC)) {                                                  /* ROM 0x9E8A */
        if (pressed & BUTTON_START) { t->timer = IDLE_FRAMES; show_main_page(); }
        if (gs.menu_option == OPT_SOUND_TEST) {
            if (pressed & (DIR_LEFT << 8)) { gs.sound_test_index--; draw_option_values(); }
            else if (pressed & (DIR_RIGHT << 8)) { gs.sound_test_index++; draw_option_values(); }
        }
        return;
    }
    switch (gs.menu_option) {
    case OPT_PASSWORD: gs.game_state_fn = state_password; begin_fade_out(t, task_leave_state, 3); break;
    case OPT_CREDITS:  gs.game_state_fn = state_level_scroll_setup;  begin_fade_out(t, task_leave_state, 3); break;
    case OPT_HINTS:    toggle_option(&gs.hints_enabled); break;
    case OPT_MUSIC:
        toggle_option(&gs.music_enabled);
        if (!gs.music_enabled) audio_stop_all(); else { gs.music_track = 1; audio_track_play(1); }
        break;
    case OPT_SFX:      toggle_option(&gs.sfx_enabled); break;
    case OPT_SOUND_TEST:
        audio_stop_all();
        gs.music_track = sound_test_track(gs.sound_test_index);
        audio_track_play(gs.music_track);
        break;
    default: break;
    }
}

/* ROM 0x9D28: the main loop of the menu */
static void task_menu_scroll(FrameTask *t) {
    uint16_t pressed = pad[0].pressed;
    planes[PLANE_B].x -= SCROLL_SPEED;
    planes[PLANE_B].hscroll = (int16_t)(planes[PLANE_B].x >> 16);
    if (!gs.menu_cursor_ready) return;
    if (gs.options_page_shown) { options_page_input(t); return; }
    if (t->timer == 0) {                                                            /* idle too long: demo (state 0x1112) */
        gs.game_state_fn = state_intro_demo;
        begin_fade_out(t, task_leave_state, 3);
        return;
    }
    if (!(pressed & BUTTON_START)) return;
    if (!gs.menu_on_options) {                                                            /* START GAME */
        gs.timer_minutes_elapsed = 0; gs.timer_frame_in_second = 0; gs.timer_second_in_minute = 0; gs.start_game_buttons = (uint8_t)pressed;
        begin_fade_out(t, task_start_game, 5);
        return;
    }
    t->timer = IDLE_FRAMES;
    if (gs.menu_on_options == 0xFF) show_options_page();
}

/* ROM 0x982E: first run of the menu task builds the screen */
static void task_menu_setup(FrameTask *t) {
    FormTargets targets; unsigned line, i;
    gs.menu_cursor_ready = 0; gs.menu_on_options = 0;
    t->fn = task_menu_scroll;
    t->timer = IDLE_FRAMES;
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    for (line = 0; line < 4; line++) for (i = 0; i < 16; i++) palette_shadow[line * 16 + i] = rom16(ROM_MENU_PALETTE + i * 2);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    form_load(g_rom + ROM_FORM_BACKGROUND, &targets, &planes[PLANE_B], NULL);
    form_load(g_rom + ROM_FORM_FOREGROUND, &targets, &planes[PLANE_A], NULL);
    text_font_load();
    if (!gs.options_page_shown) show_main_page(); else show_options_page();
    gs.palette_fade_level = FADE_LEVEL_MENU;
    world_spawn(ROM_TPL_MENU);
    fade_start(FADE_IN_FROM_BLACK, NULL, 0, FADE_LINES_0_2, 5);
    fade_start(FADE_IN_FROM_BLACK, g_rom + ROM_MENU_PALETTE, LINE3_OFFSET, 16, 10);
    hw_vdp_ctrl(VDP_REG10_COUNTER | HINT_COUNTER);
    hw_set_hint_handler(menu_hint);
    hw_vdp_ctrl(VDP_REG0_HINT_ON);
}

/* ROM 0x97EA: the menu again, on the options page */
void state_main_menu_options(void) {
    frame_task_register(sizeof(FrameTask), MENU_PRIORITY, task_menu_setup);
    gs.options_page_shown = 0xFF;
}

/* ROM 0x980C */
void state_main_menu(void) {
    frame_task_register(sizeof(FrameTask), MENU_PRIORITY, task_menu_setup);
    gs.options_page_shown = 0;
}
