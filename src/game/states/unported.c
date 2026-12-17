#include "states/states.h"
#include "game.h"
#include <stdio.h>

/* Shows nothing and keeps the frame loop running: a state that is reached but not ported yet. */
/* C only: diagnostic: a game state not ported yet */
void state_unported(const char *name) { fprintf(stderr, "state %s is not ported yet\n", name); }
/* ROM 0x1112: attract mode after the menu timed out */
void state_intro_demo(void) { state_unported("intro demo (0x1112)"); }
/* ROM 0x21E6E */
void state_level2_intro(void) { state_unported("level 2 (intro 0x21E6E)"); }
/* ROM 0x21F88, 0x21FE2 */
void state_level3_intro(void) { state_unported("level 3 (intro 0x21F88)"); }
void state_level4_intro(void) { state_unported("level 4 (intro 0x21FE2)"); }
/* ROM 0x7AE6 */
void state_all_pieces_cheat(void) { state_unported("screen of the all-pieces cheat (0x7AE6)"); }
/* ROM 0x7FAC: picks the start camera / scroll table of a level from flags 7DD9+7DD8 (CREDITS option jumps here) */
void state_level_scroll_setup(void)    { state_unported("level scroll setup (0x7FAC, reached from the CREDITS option)"); }
