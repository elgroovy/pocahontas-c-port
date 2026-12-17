#include "gfx/fade.h"
#include "gfx/palette.h"
#include "core/frame_task.h"
#include "game.h"

enum { FADE_PRIORITY = 0x1000, FADE_STEPS_START = 0x10, FADE_LEVEL_MAX = 0x10, MASK_COLOUR = 0x0EEE, MAX_TASKS = 16,
       B_MASK = 0xE00, G_MASK = 0xE0, R_MASK = 0xE, B_ONE = 0x200, G_ONE = 0x20, R_ONE = 0x2, ANIM_TABLE_ROM = 0x7A574 };

typedef struct FadeTask {
    FrameTask base;
    uint16_t  first;            /* data +4: first colour (index) */
    const uint8_t *frames;      /* +6: colour animation table */
    uint8_t   frame_count;      /* +0xA */
    uint8_t   stride;           /* +0xB */
    uint8_t   count;            /* +0xC: colours */
    uint8_t   delay;            /* +0xD */
    uint8_t   mode;             /* +0xE */
    uint8_t   counter;          /* +0xF: steps left (x2) for modes 0..4, current frame for 7/8 */
    FadeGate  gate;             /* C form of the routines the original puts in front of the update (0x7830, 0x7856, 0x78F0) */
    uint8_t   gate_state;
} FadeTask;

static FadeTask *tasks[MAX_TASKS];

/* reads a big endian word */
static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
/* forgets a finished fade and raises its done flag */
static void unlist(FadeTask *t) { unsigned i; for (i = 0; i < MAX_TASKS; i++) if (tasks[i] == t) tasks[i] = 0; gs.fade_done[t->mode] = 0xFF; }

/* ROM 0x7A03C (screen_setup): no fades, all flags "done" */
void fade_reset(void) { unsigned i; for (i = 0; i < MAX_TASKS; i++) tasks[i] = 0; for (i = 0; i < 9; i++) gs.fade_done[i] = 0xFF; }
int  fade_finished(FadeMode mode) { return gs.fade_done[mode] != 0; }

/* The three channels of a colour word, handled one nibble at a time as the ROM does. */
/* one step toward black */
static uint16_t step_down(uint16_t c) { uint16_t b = c & B_MASK, g = c & G_MASK, r = c & R_MASK; if (b) b -= B_ONE; if (g) g -= G_ONE; if (r) r -= R_ONE; return (uint16_t)(b | g | r); }
/* one step toward white */
static uint16_t step_up(uint16_t c)   { uint16_t b = c & B_MASK, g = c & G_MASK, r = c & R_MASK; if (b != B_MASK) b += B_ONE; if (g != G_MASK) g += G_ONE; if (r != R_MASK) r += R_ONE; return (uint16_t)(b | g | r); }

/* Mode 2: a channel of the display colour rises by one step while the shadow channel exceeds the threshold (0x7A372). */
static uint16_t step_in_black(uint16_t shadow, uint16_t cur, unsigned thr) {
    unsigned t = (thr & 0xFF) << 8; uint16_t b = cur & B_MASK, g = cur & G_MASK, r = cur & R_MASK;
    if ((unsigned)(shadow & B_MASK) > (t & 0xFFFF)) b += B_ONE;
    t >>= 4; if ((unsigned)(shadow & G_MASK) > t) g += G_ONE;
    t >>= 4; if ((unsigned)(shadow & R_MASK) > t) r += R_ONE;
    return (uint16_t)(b | g | r);
}
/* Mode 3: falls while the shadow channel is below the threshold (0x7A3D4). */
static uint16_t step_in_white(uint16_t shadow, uint16_t cur, unsigned thr) {
    unsigned t = (thr & 0xFF) << 8; uint16_t b = cur & B_MASK, g = cur & G_MASK, r = cur & R_MASK;
    if ((unsigned)(shadow & B_MASK) < (t & 0xFFFF)) b -= B_ONE;
    t >>= 4; if ((unsigned)(shadow & G_MASK) < t) g -= G_ONE;
    t >>= 4; if ((unsigned)(shadow & R_MASK) < t) r -= R_ONE;
    return (uint16_t)(b | g | r);
}
/* Mode 4: every channel moves one step toward the shadow colour (0x7A42C). */
static uint16_t step_toward(uint16_t shadow, uint16_t cur) {
    uint16_t out = 0, m, one; unsigned i;
    for (i = 0; i < 3; i++) {
        m = (uint16_t)(i == 0 ? B_MASK : i == 1 ? G_MASK : R_MASK); one = (uint16_t)(i == 0 ? B_ONE : i == 1 ? G_ONE : R_ONE);
        { uint16_t s = shadow & m, c = cur & m; if (s > c) c += one; else if (s < c) c -= one; out |= c; }
    }
    return out;
}

/* ROM 0x7A4B4: rotates colours right */
static void rotate_right(uint16_t *a, unsigned n) { unsigned i; uint16_t last; if (!n) return; last = a[n - 1]; for (i = n - 1; i > 0; i--) a[i] = a[i - 1]; a[0] = last; }
/* ROM 0x7A4DC: rotates colours left */
static void rotate_left(uint16_t *a, unsigned n) { unsigned i; uint16_t first; if (!n) return; first = a[0]; for (i = 0; i + 1 < n; i++) a[i] = a[i + 1]; a[n - 1] = first; }

/* ROM 0x7A4F0: display colour = blend of the shadow colour and the animation frame colour through the 8x8 table at ROM 0x7A574 */
static void animate(FadeTask *t, uint16_t *disp, const uint16_t *shadow) {
    unsigned i; const uint8_t *frame;
    if (++t->counter >= t->frame_count) t->counter = 0;
    frame = t->frames + t->counter * 2;
    for (i = 0; i < t->count; i++, frame += t->stride * 2) {
        uint16_t s = shadow[i], f = be16(frame);
        unsigned b = rom8(ANIM_TABLE_ROM + (((s >> 6) & 0x38) + ((f >> 9) & 7)));
        unsigned g = rom8(ANIM_TABLE_ROM + (((s >> 2) & 0x38) + ((f >> 5) & 7)));
        unsigned r = rom8(ANIM_TABLE_ROM + (((s << 2) & 0x38) + ((f >> 1) & 7)));
        disp[i] = (uint16_t)((((b << 4) | g) << 4) | r);
    }
}

/* ROM 0x7A272 fade_task_update */
static void fade_update(FrameTask *ft) {
    FadeTask *t = (FadeTask *)ft;
    uint16_t *disp = &palette_display[t->first], *shadow = &palette_shadow[t->first];
    unsigned i;
    if (t->gate) {
        if (!t->gate(&t->gate_state, &t->first, &t->base.timer)) return;
        disp = &palette_display[t->first]; shadow = &palette_shadow[t->first];
    }
    if (t->base.timer) return;
    if (t->mode < 5) {
        if (!t->counter) { unlist(t); frame_task_unregister(ft); return; }
        t->counter = (uint8_t)(t->counter - 2);
    }
    t->base.timer = t->delay;
    switch (t->mode) {
    case FADE_TO_BLACK:        for (i = 0; i < t->count; i++) disp[i] = step_down(disp[i]); break;
    case FADE_TO_WHITE:        for (i = 0; i < t->count; i++) disp[i] = step_up(disp[i]); break;
    case FADE_IN_FROM_BLACK:   if (gs.palette_fade_level) gs.palette_fade_level = (uint16_t)(gs.palette_fade_level - 2);
                               for (i = 0; i < t->count; i++) disp[i] = step_in_black(shadow[i], disp[i], t->counter); break;
    case FADE_IN_FROM_WHITE:   for (i = 0; i < t->count; i++) disp[i] = step_in_white(shadow[i], disp[i], t->counter); break;
    case FADE_TO_SHADOW:       for (i = 0; i < t->count; i++) disp[i] = step_toward(shadow[i], disp[i]); break;
    case FADE_ROTATE_RIGHT:    t->counter = 0xFF; rotate_right(disp, t->count); rotate_right(shadow, t->count); break;
    case FADE_ROTATE_LEFT:     t->counter = 0xFF; rotate_left(disp, t->count); rotate_left(shadow, t->count); break;
    default:                   animate(t, disp, shadow); break;
    }
}

/* ROM 0x7A054: fade_task_start: sets up the colours and registers the fade task */
static FadeTask *start(FadeMode mode, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay) {
    FadeTask *t; unsigned i, slot; uint16_t *disp, *shadow;
    for (slot = 0; slot < MAX_TASKS && tasks[slot]; slot++) {}
    if (slot == MAX_TASKS) return 0;
    if (mode == FADE_TO_BLACK) gs.palette_fade_level = 0;                 /* fade_start_mode0 */
    if (mode == FADE_IN_FROM_BLACK) gs.palette_fade_level = FADE_LEVEL_MAX; /* fade_start_mode2_dim */
    t = (FadeTask *)frame_task_register(sizeof *t, FADE_PRIORITY, fade_update);
    if (!t) return 0;
    t->first = (uint16_t)(first_colour_offset / 2); t->count = (uint8_t)count; t->delay = (uint8_t)delay; t->mode = (uint8_t)mode; t->counter = FADE_STEPS_START;
    disp = &palette_display[t->first]; shadow = &palette_shadow[t->first];
    if (mode == FADE_IN_FROM_BLACK) for (i = 0; i < count; i++) disp[i] = 0;
    if (mode == FADE_IN_FROM_WHITE) for (i = 0; i < count; i++) disp[i] = 0x0EEE;
    if (src) for (i = 0; i < count; i++) {
        uint16_t c = be16(src + i * 2) & MASK_COLOUR;
        if (mode == FADE_TO_SHADOW || mode == FADE_ANIMATE_SHADOW || mode == FADE_IN_FROM_BLACK || mode == FADE_IN_FROM_WHITE) shadow[i] = c;
        else { disp[i] = c; shadow[i] = c; }
    }
    gs.fade_done[mode] = 0;
    tasks[slot] = t;
    return t;
}

/* ROM 0x7A054: first_colour_offset = byte offset into the palette (0x40 = line 2), count colours, delay = frames per step. src = optional
 * big-endian colour words copied into the palette (display and shadow, or shadow only for modes 4 and 8; mode 2 / 3 first blank the display to black / white). Returns 0, or -1 when no task could be created. */
int fade_start(FadeMode mode, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay) {
    return start(mode, src, first_colour_offset, count, delay) ? 0 : -1;
}

/* ROM 0x7A054: a colour task with a gate that decides each frame whether it runs and on which palette line */
int fade_start_gated(FadeMode mode, unsigned first_colour_offset, unsigned count, unsigned delay, FadeGate gate) {
    FadeTask *t = start(mode, 0, first_colour_offset, count, delay);
    if (!t) return -1;
    t->gate = gate;
    return 0;
}

/* ROM 0x7A054: fade_start whose task first waits `hold` frames */
int fade_start_held(FadeMode mode, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay, unsigned hold) {
    FadeTask *t = start(mode, src, first_colour_offset, count, delay);
    if (!t) return -1;
    t->base.timer = (uint16_t)hold;
    return 0;
}

/* ROM 0x7A1A4: colour animation. frames = frames in the table, stride = words between the frames of consecutive colours; table = big-endian
 * colour words. */
int fade_start_animation(const uint8_t *table, const uint8_t *src, unsigned first, unsigned count, unsigned delay, unsigned frames, unsigned stride) {
    FadeTask *t = start(FADE_ANIMATE_SHADOW, src, first, count, delay);
    if (!t) return -1;
    t->frames = table; t->frame_count = (uint8_t)frames; t->stride = (uint8_t)stride; t->counter = 0;
    return 0;
}

/* removes one fade task */
static void drop(FadeTask *t) { unlist(t); frame_task_unregister(&t->base); }
/* ROM 0x7A1CA */
void fade_stop_all(void) { unsigned i; for (i = 0; i < MAX_TASKS; i++) if (tasks[i]) drop(tasks[i]); }
/* ROM 0x7A1EE and its entry points 0x7A218..0x7A234 */
void fade_stop_mode(FadeMode mode) { unsigned i; for (i = 0; i < MAX_TASKS; i++) if (tasks[i] && tasks[i]->mode == mode) drop(tasks[i]); }
/* ROM 0x13472 fade_start_default_fade */
void fade_to_black(void) { fade_start(FADE_TO_BLACK, 0, 0, 0x40, 1); }
