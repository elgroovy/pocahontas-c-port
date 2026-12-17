/* Game states: functions installed in gs.game_state_fn; each sets up one screen and registers its frame tasks.
 * The main loop (core/main_loop.c) runs screen_setup, the state function, then the frame loop until the state calls state_request(). */
#ifndef STATES_H
#define STATES_H

typedef void (*GameStateFn)(void);

void state_request(GameStateFn next);   /* ROM 0x9A?? pattern: sets gs.game_state_fn = next and ends the frame loop */

void state_startup(void);               /* ROM 0x8BBA: Sega logo */
void state_title_screen(void);           /* ROM 0xA9BE: title screen (music track 0) */
void state_main_menu(void);             /* ROM 0x980C: main menu */
void state_story(void);                 /* ROM 0xA2CE: story text after START GAME, leads to level 1 */
void state_intro_demo(void);            /* ROM 0x1112: attract mode after the menu timed out */
void state_password(void);              /* ROM 0x12E34 */
void state_main_menu_options(void);     /* ROM 0x97EA: main menu, opened on the options page */
void state_level3_intro(void);          /* ROM 0x21F88 */
void state_level4_intro(void);          /* ROM 0x21FE2 */
void state_all_pieces_cheat(void);      /* ROM 0x7AE6 */
void state_level_scroll_setup(void);    /* ROM 0x7FAC: picks the start camera / scroll table of a level from flags 7DD9+7DD8 (CREDITS option jumps here) */
void state_unported(const char *name);  /* placeholder body for the states above until they are ported */
void state_game_over(void);          /* ROM 0x3069E */
void state_level2_intro(void);       /* ROM 0x21E6E */
void state_meeko_bonus(void);        /* ROM 0x12A28: shown when Meeko collected 12 items in a level */
void state_level1(void);              /* ROM 0x7666 */
#endif
