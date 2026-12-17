/* The level's list of death rectangles (pointer at RAM -0x6C76, set by ROM 0x4E56A). */
#ifndef DEATH_ZONES_H
#define DEATH_ZONES_H
#include <stdint.h>
void death_zones_set(uint32_t rom_list);                 /* ROM 0x4E56A */
int  death_zone_contains(int16_t x, int16_t y);          /* ROM 0x4E570 */
#endif
