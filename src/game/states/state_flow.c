#include "states/states.h"
#include "game.h"

/* The pattern at the end of many state tasks (ROM 0x9A?? state_request_a9be and its siblings): install the next state and leave the frame loop. */
/* ROM 0xA9B0: the pattern at the end of state tasks: install the next state and stop the frame loop */
void state_request(GameStateFn next) {
    gs.game_state_fn = next;
    gs.frame_loop_done = 0xFF;
}
