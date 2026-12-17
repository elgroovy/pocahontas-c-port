/* The level's floating pickups: glide charges (ROM 0x331B2..0x336A8) and the collection pieces (ROM 0x34E54..0x355A4). */
#ifndef PICKUPS_H
#define PICKUPS_H
#include <stdint.h>
void meeko_items_start(uint32_t list);      /* ROM 0x5EFE0: items only Meeko collects */
void level_glide_pickups_start(void);      /* ROM 0x331B2: the list of gs.level_number */
void level_collection_piece_start(void);   /* ROM 0x34E54: the list of gs.level_number */
#endif
