/* Death rectangles of a level: 16 byte records (x0, y0, x1, y1 words first), sorted by x0, ending with 0x8000. */
#include "level/death_zones.h"
#include "game.h"

enum { RECORD_SIZE = 0x10, LIST_END = 0x8000 };

/* ROM 0x4E56A */
void death_zones_set(uint32_t rom_list) { gs.death_zone_list = rom_list; }

/* ROM 0x4E570 */
int death_zone_contains(int16_t x, int16_t y) {
    uint32_t p = gs.death_zone_list;
    if (!p) return 0;
    for (; rom16(p) != LIST_END; p += RECORD_SIZE) {
        if (x < (int16_t)rom16(p)) return 0;
        if (x < (int16_t)rom16(p + 4) && y >= (int16_t)rom16(p + 2) && y < (int16_t)rom16(p + 6)) return 1;
    }
    return 0;
}
