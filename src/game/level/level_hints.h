/* The timed hints of the levels: a table of 20 countdowns (RAM -0x6E0C, 6 bytes each) that show a message when they run out. */
#ifndef LEVEL_HINTS_H
#define LEVEL_HINTS_H
/* index of each hint the code arms or cancels by itself */
enum {
    HINT_SWITCH_CHARACTER = 0,   /* -0x6E0C */
    HINT_DEER = 1,               /* -0x6E06 */
    HINT_BUSH = 2,               /* -0x6E00 */
    HINT_FIRST_CLIMB = 3,        /* -0x6DFA */
    HINT_WATER = 4,              /* -0x6DF4 */
    HINT_UPPER_LEDGE = 6,        /* -0x6DE8 */
    HINT_GLIDE = 7,              /* -0x6DE2 */
    HINT_LOWER_PATH = 9          /* -0x6DD6 */
};
void level_hints_init(void);     /* ROM 0xFEDA: clears the table, marks other levels' hints done and starts the hint tasks */
#endif
