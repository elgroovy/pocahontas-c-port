/* Controller state (ROM 0x7AE0C pad init, 0x7AE6E pad_poll_all, 0x7AE90 pad_update_state; the original reads the I/O ports, here hw_read_pad).
 * Button word: bit 8 Up, 9 Down, 10 Left, 11 Right, 4 B, 5 C, 6 A, 7 Start (1 = pressed). */
#ifndef PAD_H
#define PAD_H
#include <stdint.h>

enum { PAD_UP = 0x100, PAD_DOWN = 0x200, PAD_LEFT = 0x400, PAD_RIGHT = 0x800, PAD_B = 0x10, PAD_C = 0x20, PAD_A = 0x40, PAD_START = 0x80, PAD_PORTS = 2 };

typedef struct Pad {
    uint16_t type;          /* +4: detected controller id (0xD = standard pad, 0 = none) */
    uint16_t previous;      /* +6 */
    uint16_t current;       /* +8: buttons held */
    uint16_t pressed;       /* +0xA: buttons that went down this frame */
    uint16_t repeat;        /* +0xC: pressed, plus the held buttons every `repeat_period` frames */
    uint8_t  repeat_period; /* +0xE */
    uint8_t  repeat_counter;/* +0xF */
} Pad;

extern Pad pad[PAD_PORTS];                       /* RAM -0x37F4 (pad 1), -0x37E4 (pad 2) */

void pad_init(int repeat_period);                /* ROM 0x7AE0C: period <= 0 means 1; the first repeat comes after twice the period */
void pad_poll_all(void);                         /* ROM 0x7AE6E */
/* ROM 0x7AE90 on an explicit raw word (tests and replays). Left+Right or Up+Down together keep the previous value of that axis. */
void pad_update_state(Pad *p, uint16_t raw);
#endif
