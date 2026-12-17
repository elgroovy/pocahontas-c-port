/* Title screen (ROM 0xA9BE state, setup 0xA9C0): the FORM at 0x25804E on plane A with an animated cell overlay, a parallax FORM on plane B,
 * the title sprites (world template 0xAC40) and a palette cycle. The planes drift in; after a while, or when Start is pressed, the screen
 * fades out into the main menu (0x980C). */
#include "states/states.h"
#include "assets/form.h"
#include "audio_ctl.h"
#include "core/frame_task.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "input/pad.h"
#include "object/world.h"
#include "game.h"
#include <string.h>

enum {
    ROM_PALETTE_TABLE = 0x267166, ROM_FORM_FOREGROUND = 0x25804E, ROM_FORM_BACKGROUND = 0x252F58, ROM_TPL_TITLE = 0xAC40, ROM_TITLE_PALETTE = 0xAC20,
    PALETTE_LINE3 = 0x30, SHADOW_BACKDROP = 0x200, FADE_ALL = 0x40, FADE_IN_DELAY = 2, CYCLE_FIRST_OFFSET = 0x22, CYCLE_COLOURS = 9, CYCLE_DELAY = 4,
    PRIORITY_ANIM = 0xE000, PRIORITY_SCROLL = 0x8000, PRIORITY_START = 0x6000,
    ANIM_FRAMES = 7, ANIM_DELAY = 7, SCROLL_FRAMES_WAIT = 0x78, SCROLL_FRAMES_HOLD = 0x180, FADE_OUT_DELAY = 4, BUTTON_START = 0x80,
    SCROLL_A_START = 0xF0, SCROLL_B_START = 0xC0, SCROLL_B_SPEED = 0x4000, SCROLL_A_STOP_PX = 0x20, SCROLL_A_KICK = 0xC000
};

typedef struct AnimTask { FrameTask base; uint16_t frame; } AnimTask;
typedef struct ScrollTask { FrameTask base; int32_t a, b; } ScrollTask;       /* 16.16 scroll positions of plane A (+0) and B (+4) */

static const uint8_t *anim_data;        /* -0x6E38: ANIM chunk of the foreground form */

/* ROM 0xAB98: advance the cell animation every 7 frames (frame 0 first, then 1..6) */
static void task_animate(FrameTask *t) {
    AnimTask *a = (AnimTask *)t;
    if (t->timer) return;
    t->timer = ANIM_DELAY;
    a->frame = (uint16_t)(a->frame + 1);
    if (a->frame >= ANIM_FRAMES) a->frame = 1;
    form_anim_draw_frame(anim_data, a->frame, &planes[PLANE_A]);
}

/* writes both planes' horizontal scroll */
static void scroll_apply(const ScrollTask *s) { planes[PLANE_A].hscroll = (int16_t)-(s->a >> 16); planes[PLANE_B].hscroll = (int16_t)-(s->b >> 16); }
static void scroll_step(ScrollTask *s) { s->b -= SCROLL_B_SPEED; scroll_apply(s); }              /* ROM 0xAB30 */
/* plane A eases into place */
static void scroll_ease_a(ScrollTask *s) { s->a -= s->a >> 4; }

static void task_scroll_leave_wait(FrameTask *t);
static void task_scroll_fade_when_done(FrameTask *t);
static void task_scroll_to_menu(FrameTask *t);

/* ROM 0xAAEE: both planes drift until the fade-in is over and the initial wait has passed */
static void task_scroll_in(FrameTask *t) {
    ScrollTask *s = (ScrollTask *)t;
    if (fade_finished(FADE_IN_FROM_BLACK) && t->timer == 0) { t->timer = SCROLL_FRAMES_HOLD; t->fn = task_scroll_leave_wait; return; }
    scroll_step(s);
}
/* ROM 0xAB0E: plane A eases into place, then waits */
static void task_scroll_leave_wait(FrameTask *t) {
    ScrollTask *s = (ScrollTask *)t;
    scroll_ease_a(s);
    if ((s->a >> 16) < SCROLL_A_STOP_PX) { t->fn = task_scroll_fade_when_done; t->timer = SCROLL_FRAMES_WAIT; s->a -= SCROLL_A_KICK; }
    scroll_step(s);
}
/* ROM 0xAB4C: after the hold the whole screen fades out */
static void task_scroll_fade_when_done(FrameTask *t) {
    ScrollTask *s = (ScrollTask *)t;
    scroll_ease_a(s);
    if (t->timer == 0 && fade_finished(FADE_TO_BLACK)) {
        t->fn = task_scroll_to_menu;
        fade_start(FADE_TO_BLACK, NULL, 0, FADE_ALL, FADE_OUT_DELAY);
    }
    scroll_apply(s);
}
/* ROM 0xAB82 */
static void task_scroll_to_menu(FrameTask *t) {
    ScrollTask *s = (ScrollTask *)t;
    if (fade_finished(FADE_TO_BLACK)) { state_request(state_main_menu); return; }
    scroll_apply(s);
}

static void task_wait_fade_out(FrameTask *t);
/* ROM 0xAABC: Start leaves the title screen */
static void task_start_button(FrameTask *t) {
    if (!(pad[0].pressed & BUTTON_START)) return;
    t->fn = task_wait_fade_out;
    fade_start(FADE_TO_BLACK, NULL, 0, FADE_ALL, FADE_OUT_DELAY);
}
/* ROM 0xAADA */
static void task_wait_fade_out(FrameTask *t) {
    (void)t;
    if (fade_finished(FADE_TO_BLACK)) state_request(state_main_menu);
}

/* ROM 0xA9C0 */
static void title_screen_enter(uint8_t track) {
    FormTargets targets; uint32_t size; unsigned i; ScrollTask *scroll; AnimTask *anim;
    gs.music_track = track;
    audio_track_play(track);
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;      /* the original passes the list at ROM 0xA0DC: key 0x11 = palette_shadow */
    form_load(g_rom + ROM_FORM_FOREGROUND, &targets, &planes[PLANE_A], NULL);
    anim_data = form_find_chunk(g_rom + ROM_FORM_FOREGROUND, "ANIM", &size);
    anim = (AnimTask *)frame_task_register(sizeof *anim, PRIORITY_ANIM, task_animate);
    anim->frame = 0xFFFF;
    form_load(g_rom + ROM_FORM_BACKGROUND, &targets, &planes[PLANE_B], NULL);
    world_spawn(ROM_TPL_TITLE);
    for (i = 0; i < 16; i++) palette_shadow[PALETTE_LINE3 + i] = palette_line_colours[PALETTE_LINE3 + i] = rom16(ROM_TITLE_PALETTE + i * 2);
    palette_shadow[0] = SHADOW_BACKDROP;
    fade_start(FADE_IN_FROM_BLACK, NULL, 0, FADE_ALL, FADE_IN_DELAY);
    fade_start(FADE_ROTATE_RIGHT, NULL, CYCLE_FIRST_OFFSET, CYCLE_COLOURS, CYCLE_DELAY);
    scroll = (ScrollTask *)frame_task_register(sizeof *scroll, PRIORITY_SCROLL, task_scroll_in);
    scroll->a = (int32_t)SCROLL_A_START << 16; scroll->b = (int32_t)SCROLL_B_START << 16;
    scroll->base.timer = SCROLL_FRAMES_WAIT;
    gs.fade_done[FADE_TO_BLACK] = 0xFF;
    frame_task_register(sizeof(FrameTask), PRIORITY_START, task_start_button);
}

/* ROM 0xA9BE */
void state_title_screen(void) { title_screen_enter(0); }
