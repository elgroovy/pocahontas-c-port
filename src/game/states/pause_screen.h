/* The pause screen of a level (ROM 0x398C..0x3D62, 0x40D0..0x4570): the ring of ability icons. */
#ifndef PAUSE_SCREEN_H
#define PAUSE_SCREEN_H
void pause_screen_start(void);    /* ROM 0x398C: watches gs.pause_requested */
#endif
