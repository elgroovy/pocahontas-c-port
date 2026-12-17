/* Palette fades and colour animation (ROM 0x7A054 fade_task_start .. 0x7A2CE fade_task_update, 0x7A4F0 palette animation).
 * A fade is a frame task that edits palette_display (what the VDP shows) and/or palette_shadow (full brightness colours) a step at a time.
 * Colour words use 3 bits per channel (0x0BGR with even values 0..14).
 * Modes: 0 fade to black, 1 fade to white, 2 fade in from black to the shadow palette, 3 fade in from white, 4 move to the shadow palette,
 * 5 rotate right, 6 rotate left (both run until stopped), 7 / 8 play a table of colour frames (8 only sets the shadow palette at the start). */
#ifndef FADE_H
#define FADE_H
#include <stdint.h>

typedef enum { FADE_TO_BLACK, FADE_TO_WHITE, FADE_IN_FROM_BLACK, FADE_IN_FROM_WHITE, FADE_TO_SHADOW, FADE_ROTATE_RIGHT, FADE_ROTATE_LEFT, FADE_ANIMATE, FADE_ANIMATE_SHADOW, FADE_MODES } FadeMode;

/* ROM 0x7A054: first_colour_offset = byte offset into the palette (0x40 = line 2), count colours, delay = frames per step.
 * src = optional big-endian colour words copied into the palette (display and shadow, or shadow only for modes 4 and 8; mode 2 / 3 first blank
 * the display to black / white). Returns 0, or -1 when no task could be created. */
int  fade_start(FadeMode mode, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay);
/* the same, but the first step waits `hold` frames (the caller writes the task's timer) */
/* A gate runs before the task each frame: returns 0 to skip it; may move the first colour (index) and hold the task. */
typedef int (*FadeGate)(uint8_t *state, uint16_t *first_colour, uint16_t *timer);
int  fade_start_gated(FadeMode mode, unsigned first_colour_offset, unsigned count, unsigned delay, FadeGate gate);
int  fade_start_held(FadeMode mode, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay, unsigned hold);
/* ROM 0x7A1A4: colour animation. frames = frames in the table, stride = words between the frames of consecutive colours; table = big-endian colour words. */
int  fade_start_animation(const uint8_t *table, const uint8_t *src, unsigned first_colour_offset, unsigned count, unsigned delay, unsigned frames, unsigned stride);
void fade_stop_all(void);                      /* ROM 0x7A1CA */
void fade_stop_mode(FadeMode mode);            /* ROM 0x7A1EE and its entry points 0x7A218..0x7A234 */
void fade_reset(void);                         /* ROM 0x7A03C (screen_setup): no fades, all flags "done" */
int  fade_finished(FadeMode mode);             /* gs.fade_done[mode] */
void fade_to_black(void);                      /* ROM 0x13472 fade_start_default_fade */
#endif
