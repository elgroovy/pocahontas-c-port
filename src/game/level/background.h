/* Level background planes (ROM 0x2976 plane_background_setup .. 0x3112): descriptor install, tile streaming and the nametable fillers. */
#ifndef BACKGROUND_H
#define BACKGROUND_H
#include <stdint.h>
#include "../gfx/plane.h"

/* Map description of one plane (ROM descriptor: +0 attr, +4 blocks, +8 row stride, +0xA map, +0xE map stride, +0x10/+0x12 size, +0x14 tile source base). */
typedef struct BgMap {
    uint32_t map, blocks, attr;       /* ROM addresses (plane +8, +0xC, +0x10) */
    uint16_t map_stride;              /* +0x14: bytes per map row */
    uint16_t block_stride;            /* +0x16: bytes per row of the block store */
    uint16_t attr_stride;             /* +0x18: bytes per row of the attribute store */
} BgMap;

extern BgMap bg_maps[2];

/* ROM 0x2A84: installs a descriptor into plane A (map pointers, size limits, scroll low bits, default metatile fillers 0x2F54/0x2FF6). */
void bg_descriptor_install(Plane *p, BgMap *m, uint32_t descriptor);
/* ROM 0x2976: a0 = background asset list {descriptor, ?, region table, tile source list}; called by planes_setup_ab as its callback with plane A positions. */
void plane_background_setup(uint32_t asset_list, int x, int y);   /* ctx variants below take the list through PlaneSetupFn */
/* ROM 0x2A66 plane_setup_parallax_scroll: plane_background_setup + the run-length fillers (0x2B02 / 0x2D8E) on plane A. */
void plane_setup_parallax_scroll(uint32_t asset_list, int x, int y);
void plane_setup_parallax_callback(void *asset_list_rom, int x, int y);  /* PlaneSetupFn adapter: ctx = (void*)(uintptr_t)list */

void bg_fill_column_runs(Plane *p, uint16_t *out, int tx, int ty, int count);   /* ROM 0x2B02 */
void bg_fill_row_runs(Plane *p, uint16_t *out, int tx, int ty, int count);      /* ROM 0x2D8E */
void bg_fill_column_metatile(Plane *p, uint16_t *out, int tx, int ty, int count); /* ROM 0x2F54 */
void bg_fill_row_metatile(Plane *p, uint16_t *out, int tx, int ty, int count);    /* ROM 0x2FF6 */
#endif
