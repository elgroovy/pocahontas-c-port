/* Level 1's small life: insects that visit the open flowers (ROM 0x32CF0) and effects that appear at random in fixed areas (ROM 0x55176). */
#ifndef CRITTERS_H
#define CRITTERS_H
void level1_hopping_animals_start(void); /* ROM 0x5B23A */
void level_insects_start(void);          /* ROM 0x32CF0 */
void level_random_effects_start(void);   /* ROM 0x55176 */
#endif
