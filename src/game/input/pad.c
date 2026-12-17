#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "input/pad.h"
#include "game.h"

enum { PAD_TYPE_STANDARD = 0xD, HW_DIR_MASK = 0x0F, HW_BUTTON_MASK = 0xF0, DIR_SHIFT = 8,
       AXIS_X = PAD_LEFT | PAD_RIGHT, AXIS_Y = PAD_UP | PAD_DOWN, KEEP_Y_AND_FACE = 0x030F, KEEP_X = 0x0C00, CLEAR_Y_AND_FACE = 0xFCF0 };

Pad pad[PAD_PORTS];

/* ROM 0x7AE54 / 0x7AE0C */
void pad_init(int repeat_period) {
    unsigned i;
    if (repeat_period <= 0) repeat_period = 1;
    for (i = 0; i < PAD_PORTS; i++) {
        pad[i] = (Pad){ 0 };
        pad[i].repeat_period = (uint8_t)repeat_period; pad[i].repeat_counter = (uint8_t)(repeat_period * 2);
        pad[i].type = PAD_TYPE_STANDARD;                         /* the original detects the controller; the host always provides a standard pad */
    }
}

/* ROM 0x7AE90 */
void pad_update_state(Pad *p, uint16_t raw) {
    uint16_t prev;
    if ((raw & AXIS_X) == AXIS_X) raw = (uint16_t)((raw & ~AXIS_X) | (p->current & KEEP_X));
    else if ((raw & AXIS_Y) == AXIS_Y) raw = (uint16_t)((raw & CLEAR_Y_AND_FACE) | (p->current & KEEP_Y_AND_FACE));
    prev = p->current; p->previous = prev; p->current = raw;
    p->pressed = (uint16_t)(raw & ~prev); p->repeat = p->pressed;
    if (raw == p->previous) {
        if (--p->repeat_counter == 0) { p->repeat = raw; p->repeat_counter = p->repeat_period; }
    } else p->repeat_counter = (uint8_t)(p->repeat_period * 2);
}

/* ROM 0x7AF00 pad_read_raw: active-low port byte -> button word (3-button pad path of 0x7AF12) */
static uint16_t read_raw(int port) {
    uint8_t hw = (uint8_t)~hw_read_pad(port);
    return (uint16_t)((hw & HW_BUTTON_MASK) | ((unsigned)(hw & HW_DIR_MASK) << DIR_SHIFT));
}

/* Debugging aid: POCA_PAD="frame:buttons,frame:buttons,..." (hex buttons, held from that frame on until the next entry), e.g. POCA_PAD=0:0,200:800 */
/* C only: test aid: pad input scripted by the POCA_PAD variable */
static uint16_t debug_script_buttons(void) {
    static unsigned frame; static const char *spec; static int init;
    unsigned f, b; uint16_t held = 0; const char *p;
    if (!init) { init = 1; spec = getenv("POCA_PAD"); }
    frame++;
    if (!spec) return 0;
    for (p = spec; sscanf(p, "%u:%x", &f, &b) == 2; ) { if (frame >= f) held = (uint16_t)b; p = strchr(p, ','); if (!p) break; p++; }
    return held;
}

/* ROM 0x7AE6E */
void pad_poll_all(void) {
    int i;
    for (i = 0; i < PAD_PORTS; i++) {
        uint16_t raw = pad[i].type == PAD_TYPE_STANDARD ? read_raw(i) : 0;
        if (i == 0) raw |= debug_script_buttons();
        pad_update_state(&pad[i], raw);
    }
}
