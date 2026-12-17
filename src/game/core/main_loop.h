/* Boot and main loop (ROM 0xD32 game_init / 0xDD0 main_loop, 0xEF6 screen_setup, 0xDE8 frame_update_loop).
 * The game is a chain of state functions: main_loop runs screen_setup, then the current state (gs.game_state_fn), which sets up a screen and
 * calls frame_update_loop until it ends the loop (gs.frame_loop_done) and may select the next state. */
#ifndef MAIN_LOOP_H
#define MAIN_LOOP_H

void game_init(void);               /* ROM 0xD32: cold/warm start flags, first state, audio */
void game_run_frame_of_state(void); /* one main_loop iteration: screen_setup, state function, frame_update_loop */
void screen_setup(void);            /* ROM 0xEF6: resets VDP, heap, tasks, pads, planes */
void frame_update_loop(void);       /* ROM 0xDE8: frames until gs.frame_loop_done */
void frame_update_once(void);       /* the body of one iteration of that loop */
void game_main(void);               /* never returns */
#endif
