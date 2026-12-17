/* Level infrastructure shared by all levels (ROM 0x770C8 level_data_set, 0x4267E camera_restore_saved_position, 0x3154 camera_scroll_init). */
#ifndef LEVEL_H
#define LEVEL_H
#include <stdint.h>

void level_data_set(uint32_t object_list_rom, uint32_t spatial_index_rom);   /* 0x770C8: stores both ROM pointers and clears the collision lists */
void camera_restore_saved_position(unsigned checkpoint);                      /* 0x4267E */
void camera_scroll_restart(void);                                             /* 0x3178 */
void camera_scroll_update(void);                                              /* 0x31E0 */
void camera_scroll_init(uint32_t camera_list_rom);                            /* 0x3154 */
void level_palette_swap(uint32_t palette_set_rom);                         /* 0x34C0 */
uint32_t camera_region_record(void);       /* -0x6E6E: record of the active camera region */
uint16_t camera_palette_line(void);        /* -0x6E76: palette line of its background set */
void level_palette_reset(void);                                                /* ROM 0x2060 / 0x20C6 clear the held set */
#endif
