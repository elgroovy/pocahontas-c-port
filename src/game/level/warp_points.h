/* The level's warp points (ROM 0x49B8..0x4A2C). */
#ifndef WARP_POINTS_H
#define WARP_POINTS_H
#include <stdint.h>
void warp_points_start(uint32_t table);    /* ROM 0x4A0A */
#endif
