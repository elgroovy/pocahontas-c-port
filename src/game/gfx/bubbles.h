/* Bubbles around Pocahontas while she swims (ROM 0x710B4..0x71524). */
#ifndef BUBBLES_H
#define BUBBLES_H
#include <stdint.h>
/* point_list: (x, y) words ended by a zero long; area_list: 16 byte records {x0, y0, x1, y1, vx, vy} ended by 0x8000 */
void bubbles_start(uint32_t point_list, uint32_t area_list, uint16_t count);    /* ROM 0x710B4 */
#endif
