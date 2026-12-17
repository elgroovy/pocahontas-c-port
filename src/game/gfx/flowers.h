/* Level 1's flowers that open as Pocahontas passes (ROM 0x525EE..0x52812) and the butterflies that visit the open ones (ROM 0x4572..0x485A). */
#ifndef FLOWERS_H
#define FLOWERS_H
#include "state.h"
void level1_flowers_start(void);        /* ROM 0x525EE */
void level1_butterflies_start(void);    /* ROM 0x4572 */
const Point16 *flowers_open_list(unsigned *count);   /* screen positions of the open flowers drawn this frame (RAM -0x6C58) */
#endif
