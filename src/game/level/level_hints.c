/* Timed hints (ROM 0xFEDA..0x10336, 0x103AC): the table of countdowns and, for level 1, the task that arms and cancels them from where
 * Pocahontas and Meeko are. The trigger tasks of levels 2 and 3 are not ported (those levels are not). */
#include "level/level_hints.h"
#include "core/frame_task.h"
#include "text/text.h"
#include "player/player.h"
#include "game.h"

enum {
    ROM_HINT_MESSAGES = 0x117F8, ROM_MESSAGE_PUZZLE_DONE = 0x11BD4, ROM_MESSAGE_AFTER_STING = 0x11B76,
    COUNTDOWN_PRIORITY = 0x8000, TRIGGER_PRIORITY = 0x1000, HINT_FRAMES = 0xE10, LOWER_PATH_FRAMES = 0x258
};

/* whole pixel x of an actor's own position */
static int16_t x_of(const OwnerState *a) { return (int16_t)(a->x >> 16); }
/* whole pixel y of an actor's own position */
static int16_t y_of(const OwnerState *a) { return (int16_t)(a->y >> 16); }

/* ROM 0x103AC: counts the running hints down and shows the ones that expire */
static void countdown_task(FrameTask *task) {
    unsigned i;
    (void)task;
    if (gs.engine_paused) return;
    for (i = 0; i < HINT_COUNT; i++) {
        HintTimer *h = &gs.hints[i];
        if (h->done || !h->frames || --h->frames) continue;
        h->done = 0xFF;
        text_message_show(ROM_HINT_MESSAGES + h->message);
    }
}

/* ROM 0x1026C: level 1's hint triggers (positions are the actors' own words, without the anchor) */
static void level1_trigger_task(FrameTask *task) {
    const OwnerState *p = player.object, *m = gs.meeko_actor;
    (void)task;
    if (!p || !m) return;
    if (!gs.puzzle_message_shown && x_of(m) < 0xC66 && x_of(p) > 0xE80) {
        text_message_show(ROM_MESSAGE_PUZZLE_DONE);
        gs.puzzle_message_shown = 0xFF;
        gs.hints[HINT_GLIDE].frames = HINT_FRAMES;
    }
    if (gs.hints[HINT_WATER].frames && x_of(p) > 0xA0D && y_of(p) > 0x55F) gs.hints[HINT_WATER].done = 0xFF;
    if (!gs.hints[HINT_UPPER_LEDGE].done) {
        if (x_of(m) > 0x16E0) gs.hints[HINT_UPPER_LEDGE].done = 0xFF;
        else if (x_of(p) > 0x15C0 && !gs.hints[HINT_UPPER_LEDGE].frames) gs.hints[HINT_UPPER_LEDGE].frames = HINT_FRAMES;
    }
    if (!gs.hints[HINT_LOWER_PATH].done && !gs.hints[HINT_LOWER_PATH].frames && x_of(p) > 0x1335 && y_of(p) > 0x3E0)
        gs.hints[HINT_LOWER_PATH].frames = LOWER_PATH_FRAMES;
    if (!gs.sting_hint_shown && gs.meeko_was_stung && x_of(p) > 0xCA0) {
        gs.sting_hint_shown = 0xFF;
        text_message_show(ROM_MESSAGE_AFTER_STING);
    }
}

/* ROM 0xFEDA */
void level_hints_init(void) {
    /* message offset and the level it belongs to, per record */
    static const struct { uint16_t message; uint8_t level; } table[HINT_COUNT] = {
        { 0x1B0, 1 }, { 0x234, 1 }, { 0x2CA, 1 }, { 0x318, 1 }, { 0x3AC, 1 }, { 0x3DC, 1 }, { 0x50A, 1 }, { 0x45E, 1 }, { 0x426, 1 }, { 0x1F0, 1 },
        { 0x53C, 2 }, { 0xB0E, 2 }, { 0xB44, 2 }, { 0xB8A, 2 }, { 0xFE6, 3 }, { 0xD0C, 3 }, { 0xBB8, 3 }, { 0xDA0, 3 }, { 0xDE2, 3 }, { 0xF46, 3 }
    };
    unsigned i;
    gs.sting_hint_shown = 0; gs.meeko_was_stung = 0;                     /* and -0x6D8E, -0x6D8C: flags of levels 2 and 3 */
    for (i = 0; i < HINT_COUNT; i++) {
        gs.hints[i].done = table[i].level == gs.level_number ? 0 : 0xFF;
        gs.hints[i].frames = 0;
        gs.hints[i].message = table[i].message;
    }
    frame_task_register(sizeof(FrameTask), COUNTDOWN_PRIORITY, countdown_task);
    if (gs.level_number == 1) {
        gs.puzzle_message_shown = 0;
        frame_task_register(sizeof(FrameTask), TRIGGER_PRIORITY, level1_trigger_task);
    }
}
