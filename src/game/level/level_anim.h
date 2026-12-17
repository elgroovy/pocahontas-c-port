/* The living scenery of level 1: animated background tiles (ROM 0x27BC), gated colour cycles and the waterfall's sound (ROM 0x773C). */
#ifndef LEVEL_ANIM_H
#define LEVEL_ANIM_H
#include <stdint.h>
void tile_animations_start(uint32_t list);    /* ROM 0x27BC */
void level1_palette_cycles_start(void);       /* ROM 0x773C */
#endif
