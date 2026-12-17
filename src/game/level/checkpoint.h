/* Checkpoints (ROM 0x42324..0x427xx signs and save block, 0x438FA..0x43AD2 leaf burst, 0x37612..0x379FA level entrances). */
#ifndef CHECKPOINT_H
#define CHECKPOINT_H
#include <stdint.h>
void checkpoint_setup(unsigned level_index);    /* ROM 0x42324: spawns the level's signs; the first time also saves the start */
void checkpoint_restore(void);                  /* ROM 0x42608 player_state_restore */
void level_entrance_walk_in(void);              /* ROM 0x37752: she walks into the level */
void level_entrance_leaves(void);               /* ROM 0x37612: she reappears in a swirl of leaves */
#endif
