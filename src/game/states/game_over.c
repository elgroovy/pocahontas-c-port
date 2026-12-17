/* The game over screen (ROM 0x3069E..0x30974): a picture, "CONTINUE?  NO  YES" and a spirit that glides to the chosen answer. Left / Right
 * choose, a button confirms; the screen fades out and the state named by -0x6D8A follows with the answer in -0x6D42. */
#include "states/states.h"
#include "core/frame_task.h"
#include "object/world.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "assets/form.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "gfx/fade.h"
#include "input/pad.h"
#include "text/text.h"
#include "audio_ctl.h"
#include "game.h"
#include <string.h>

enum {
    ROM_PALETTE_TABLE = 0x267166, ROM_PICTURE = 0x30976, ROM_TEXT_COLOURS = 0x325C2, ROM_QUESTION = 0x32602, ROM_YES = 0x32640, ROM_NO = 0x32644,
    TPL_CHOICE_GROUP = 0x3077A, TPL_SPIRIT = 0x308E2, TRACK_GAME_OVER = 2, PRIORITY = 0x1F4, FADE_ALL = 0x40,
    ATTR_CHOSEN = 0x2000, ATTR_OTHER = 0x4000, ANSWER_ROW = 0xF, YES_COLUMN = 0x1C, NO_COLUMN = 0xB, NO_ANSWER = 0x80, CONTINUE_LIVES = 5,
    ANY_BUTTON = 0xF0, SPIRIT_X_START = 0xA0, SPIRIT_X_NO = 0x50, SPIRIT_X_YES = 0xC8, SPIRIT_Y = 0x78
};

typedef struct GameOverTask { FrameTask base; uint16_t font; uint8_t answer, step; } GameOverTask;
typedef enum { STEP_FADE_IN, STEP_CHOOSE, STEP_LEAVE, STEP_FADING } GameOverStep;

static const char *rom_string(uint32_t a) { return (const char *)(g_rom + a); }

/* ROM 0x3084C: the chosen answer is lit */
static void draw_answers(const GameOverTask *t) {
    uint16_t yes = t->answer ? ATTR_CHOSEN : ATTR_OTHER, no = t->answer ? ATTR_OTHER : ATTR_CHOSEN;
    text_draw_string(&planes[PLANE_A], YES_COLUMN, ANSWER_ROW, rom_string(ROM_YES), t->font, yes);
    text_draw_string(&planes[PLANE_A], NO_COLUMN, ANSWER_ROW, rom_string(ROM_NO), t->font, no);
}

/* ROM 0x307A2..0x308E0 */
static void game_over_task(FrameTask *task) {
    GameOverTask *t = (GameOverTask *)task; uint16_t pressed = pad[0].pressed;
    switch ((GameOverStep)t->step) {
    case STEP_FADE_IN:                                                                       /* ROM 0x30800 */
        if (fade_finished(FADE_IN_FROM_BLACK)) t->step = STEP_CHOOSE;
        break;
    case STEP_CHOOSE:                                                                        /* ROM 0x30810 */
        if (pressed & PAD_RIGHT) { t->answer = 0xFF; draw_answers(t); }
        if (pressed & PAD_LEFT) { t->answer = 0; draw_answers(t); }
        if ((pressed & ANY_BUTTON) && t->answer != NO_ANSWER) t->step = STEP_LEAVE;
        break;
    case STEP_LEAVE:                                                                         /* ROM 0x308B0 */
        fade_to_black();
        t->step = STEP_FADING;
        break;
    case STEP_FADING:                                                                        /* ROM 0x308BE */
        if (!fade_finished(FADE_TO_BLACK)) return;
        gs.continue_chosen = t->answer;
        frame_task_unregister(task);
        if (gs.continuation_fn) gs.continuation_fn();
        break;
    }
}

/* ---- the spirit (group 0x3077A, actor script 0x308F6) ---- */
static void spirit_ctrl(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }   /* ROM 0x3090E */
static void spirit_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x30910 */
    (void)link; container_spawn_in_list_a(self, TPL_SPIRIT, o); o->work_0 = SPIRIT_X_START; o->work_1 = SPIRIT_Y;
}
static void spirit_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x30934 */
    (void)self; (void)link;
    if (pad[0].pressed & PAD_LEFT) o->work_0 = SPIRIT_X_NO;
    if (pad[0].pressed & PAD_RIGHT) o->work_0 = SPIRIT_X_YES;
    o->x += (int32_t)((uint32_t)(uint16_t)(o->work_0 - (uint16_t)(o->x >> 16)) << 16) >> 3;
    o->y += (int32_t)((uint32_t)(uint16_t)(o->work_1 - (uint16_t)(o->y >> 16)) << 16) >> 3;
}

void objscripts_register_game_over(void) {
    script_register(0x3090E, spirit_ctrl); script_register(0x30910, spirit_init); script_register(0x30934, spirit_state);
}

/* ROM 0x3069E */
void state_game_over(void) {
    GameOverTask *t; FormTargets targets; unsigned i;
    audio_stop_all();
    audio_track_play(TRACK_GAME_OVER);
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    memset(&targets, 0, sizeof targets); targets.palette = palette_shadow;
    form_load_bhc3(ROM_PICTURE, &targets, &planes[PLANE_B]);
    t = (GameOverTask *)frame_task_register(sizeof *t, PRIORITY, game_over_task);
    if (!t) return;
    t->answer = NO_ANSWER;
    t->font = form_body_load(g_rom + TEXT_FONT_BODY_ROM);
    for (i = 0; i < 32; i++) palette_shadow[16 + i] = rom16(ROM_TEXT_COLOURS + i * 2);   /* ROM 0x307A2: lines 1 and 2 */
    text_draw_string(&planes[PLANE_A], 0, 0, rom_string(ROM_QUESTION), t->font, ATTR_CHOSEN);
    fade_start(FADE_IN_FROM_BLACK, 0, 0, FADE_ALL, 1);
    world_spawn(TPL_CHOICE_GROUP);
    gs.lives = CONTINUE_LIVES; gs.saved.lives = CONTINUE_LIVES;                           /* ROM 0x30760 */
}
