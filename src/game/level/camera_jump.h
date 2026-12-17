/* The camera jump (ROM 0x2550 .. 0x27BC): when the camera has to move far at once, the screen fades to black, the view is rebuilt at the
 * new position and fades back in. Used on a change of character and by Meeko's climbing walls. */
#ifndef CAMERA_JUMP_H
#define CAMERA_JUMP_H

/* ROM 0x2550: jumps to the camera position (x, y) */
void camera_jump_to(int x, int y);
/* ROM 0x2564: the same, but only when (x, y) is more than a screen away (a fade in that is still running defers the check) */
void camera_jump_to_if_far(int x, int y);
#endif
