#include <string.h>
#include "background.h"
#include "tile_stream.h"
#include "level.h"
#include "../game.h"
#include "../core/frame_task.h"
#include "../gfx/dma.h"
#include "../gfx/vram.h"

BgMap bg_maps[2];
static uint32_t stream_source_base;                 /* RAM -0x7C7A */

/* ---- fillers ---------------------------------------------------------------------------------------------------------------------------- */
/* Tile word = (block word & 0x81FF) + tile_base[source id] | flip bits; the id is bits 1..6 of the block word's high byte, 0 = empty cell. */
static uint16_t run_cell(uint32_t word_addr, unsigned flips) {
    unsigned id = rom8(word_addr) & 0x7E;
    if (!id) return 0;
    return (uint16_t)(((rom16(word_addr) & 0x81FF) + tile_stream_tile_base(id >> 1)) | (flips & 0x1800));
}

void bg_fill_column_runs(Plane *p, uint16_t *out, int tx, int ty, int count) {   /* ROM 0x2B02 */
    const BgMap *m = (const BgMap *)p->user;
    int n = 0, d2 = count, d5 = (ty * 2) & ~7, x = tx & 3, y = ty & 3, rows = 4 - y;
    uint32_t a3 = m->blocks + (uint16_t)(y * m->block_stride), a4 = m->attr + ((uint16_t)(y * m->block_stride) >> 3);
    if (!count) return;
    for (;;) {
        uint32_t run = m->map + (uint16_t)d5;
        int d3, col = tx >> 2;
        d2 -= rows; if (d2 < 0) { rows += d2; d2 = 0; }
        d3 = rows;
        if (rom16(run + 2) && (col -= (int16_t)rom16(run)) >= 0 && col < (int16_t)rom16(run + 2)) {
            uint32_t list = run + (int32_t)rom32(run + 4);
            unsigned idx = rom16(list + col * 2) * 8u;
            unsigned rot = (((x * 2 + idx) & 6) ^ 6) + 5;
            uint32_t w = a3 + idx + x * 2, a = a4 + (idx >> 3);
            while (d3-- > 0) {
                unsigned attr = rom8(a), flips = ((attr >> rot) | (attr << (16 - rot))) & 0xFFFF;   /* ror.w rot */
                out[n++] = run_cell(w, flips);
                w += m->block_stride; a += m->attr_stride;
            }
        } else while (d3-- > 0) out[n++] = 0;
        a3 = m->blocks; a4 = m->attr; d5 += 8; rows = 4;
        if (!d2) break;
    }
}

void bg_fill_row_runs(Plane *p, uint16_t *out, int tx, int ty, int count) {      /* ROM 0x2D8E */
    const BgMap *m = (const BgMap *)p->user;
    int n = 0, d2 = count, d4 = tx >> 2, d5 = (ty * 2) & ~7, x = tx & 3, y = ty & 3, d3 = 4 - (tx & 3), remain;
    uint32_t row_off = (uint16_t)(y * m->block_stride), run = m->map + (uint16_t)d5, a3 = m->blocks + x * 2, list;
    if (!count) return;
    if (!rom16(run + 2)) goto zeros;
    d4 -= (int16_t)rom16(run);
    if (d4 < 0) {                                       /* the run starts to the right: blank cells first */
        d4 = ~d4; d4 *= 4; d3 += d4;
        d2 -= d3; if (d2 < 0) { d3 += d2; d2 = 0; }
        while (d3-- > 0) out[n++] = 0;
        if (!d2) return;
        a3 = m->blocks; d3 = 4; x = 0; d4 = 0;
    }
    remain = (int16_t)~(d4 - (int16_t)rom16(run + 2));
    if (remain < 0) goto zeros;
    list = run + (int32_t)rom32(run + 4) + d4 * 2;
    for (;;) {
        unsigned idx = rom16(list) * 8u + row_off, rot = (x * 2 + idx) & 6, left = (rot >> 1) ^ 3, attr;
        uint32_t w = a3 + idx, a = m->attr + (idx >> 3);
        list += 2;
        attr = (unsigned)rom8(a) << (5 + rot);
        d2 -= d3; if (d2 < 0) { d3 += d2; d2 = 0; }
        while (d3-- > 0) {
            out[n++] = run_cell(w, attr);
            attr <<= 2; w += 2;
            if (left-- == 0) break;
        }
        d3 = 4; x = 0; a3 = m->blocks;
        if (!d2) return;
        if (--remain < 0) break;
    }
zeros:
    while (d2-- > 0) out[n++] = 0;
}

/* Metatile fillers: map = long block offsets per 4x4 tile cell; the tile source id is a byte of the attribute store. */
/* nametable word of one map cell */
static uint16_t meta_cell(uint32_t word_addr, uint32_t id_addr) {
    unsigned id = rom8(id_addr);
    return id ? (uint16_t)((rom16(word_addr) & 0x9FFF) + tile_stream_tile_base(id)) : 0;
}

void bg_fill_column_metatile(Plane *p, uint16_t *out, int tx, int ty, int count) {   /* ROM 0x2F54 */
    const BgMap *m = (const BgMap *)p->user;
    int n = 0, d2 = count, x = tx & 3, y = ty & 3, rows = 4 - y;
    uint32_t cell, off, a3, a4;
    if (!count) return;
    cell = m->map + (uint32_t)((ty >> 2) * m->map_stride + (tx >> 2) * 4);
    off = (uint16_t)(y * m->block_stride) + x * 2;
    a3 = m->blocks + rom32(cell) + off; a4 = m->attr + (rom32(cell) >> 1) + (off >> 1);
    for (;;) {
        d2 -= rows; if (d2 < 0) { rows += d2; d2 = 0; }
        while (rows-- > 0) {
            out[n++] = meta_cell(a3, a4);
            a3 += m->block_stride; a4 += m->attr_stride;
        }
        if (!d2) break;
        cell += m->map_stride;
        a3 = m->blocks + rom32(cell) + x * 2; a4 = m->attr + (rom32(cell) >> 1) + x;
        rows = 4;
    }
}

void bg_fill_row_metatile(Plane *p, uint16_t *out, int tx, int ty, int count) {      /* ROM 0x2FF6 */
    const BgMap *m = (const BgMap *)p->user;
    int n = 0, d2 = count, x = tx & 3, y = ty & 3, cols = 4 - x;
    uint32_t cell, row, off, a3, a4;
    if (!count) return;
    cell = m->map + (uint32_t)((ty >> 2) * m->map_stride + (tx >> 2) * 4);
    row = (uint16_t)(y * m->block_stride); off = row + x * 2;
    a3 = m->blocks + rom32(cell) + off; a4 = m->attr + (rom32(cell) >> 1) + (off >> 1);
    for (;;) {
        d2 -= cols; if (d2 < 0) { cols += d2; d2 = 0; }
        while (cols-- > 0) { out[n++] = meta_cell(a3, a4); a3 += 2; a4 += 1; }
        if (!d2) break;
        cell += 4;
        a3 = m->blocks + rom32(cell) + row; a4 = m->attr + (rom32(cell) >> 1) + (row >> 1);
        cols = 4;
    }
}

/* ---- setup ------------------------------------------------------------------------------------------------------------------------------ */
void bg_descriptor_install(Plane *p, BgMap *m, uint32_t d) {      /* ROM 0x2A84 */
    stream_source_base = rom32(d + 0x14);
    m->map = rom32(d + 0xA); m->blocks = rom32(d + 4); m->attr = rom32(d);
    m->map_stride = rom16(d + 0xE); m->block_stride = rom16(d + 8); m->attr_stride = (uint16_t)(rom16(d + 8) >> 1);
    p->max_x = (int16_t)rom16(d + 0x10); p->max_y = (int16_t)rom16(d + 0x12);
    p->min_x = p->min_y = 0; p->pending_x = p->pending_y = 0;
    p->hscroll = (int16_t)(plane_x_px(p) & 7); p->vscroll = (int16_t)(plane_y_px(p) & 7);
    p->user = m; p->fill_column = bg_fill_column_metatile; p->fill_row = bg_fill_row_metatile;
}

static void camera_stream_task(FrameTask *t) {                     /* ROM 0x312E frame_task_00312E */
    const Plane *a = &planes[PLANE_A];
    (void)t;
    tile_stream_update(plane_x_px(a) + 0xA0, plane_y_px(a) + 0x70, 0x1B3A - 2 * dma_queue_total_words());
}

void plane_background_setup(uint32_t list, int x, int y) {          /* ROM 0x2976 */
    uint32_t desc = rom32(list);
    Plane *a = &planes[PLANE_A], *b = &planes[PLANE_B];
    int32_t tiles;
    y += 0xE0; if (y > (int16_t)rom16(desc + 0x12)) y = (int16_t)rom16(desc + 0x12); y -= 0xE0;
    x += 0x140; if (x > (int16_t)rom16(desc + 0x10)) x = (int16_t)rom16(desc + 0x10); x -= 0x140;
    plane_set_x_px(a, x); plane_set_y_px(a, y);
    tiles = vram_block_alloc(0x9900);                               /* ROM 0x2AF6 vram_alloc_bg_tiles */
    a->tag = (uint16_t)tiles; b->tag = (uint16_t)(tiles + 0x8000);
    bg_descriptor_install(a, &bg_maps[0], desc);
    level_palette_reset();
    tile_stream_init(rom32(list + 8), rom32(list + 0xC), stream_source_base, a->tag);
    tile_stream_update(gs.camera_x + 0xA0, gs.camera_y + 0x70, 0x7FFE);
    tile_stream_update(gs.camera_x + 0xA0, gs.camera_y + 0x70, 0x7FFE);
    dma_queue_flush();
    frame_task_register(sizeof(FrameTask), 0xD, camera_stream_task);
}

void plane_setup_parallax_scroll(uint32_t list, int x, int y) {   /* ROM 0x2A66 */
    Plane *a = &planes[PLANE_A];
    plane_background_setup(list, x, y);
    a->fill_column = bg_fill_column_runs; a->fill_row = bg_fill_row_runs;
    bg_maps[0].attr_stride = (uint16_t)(bg_maps[0].attr_stride >> 2);
}

/* ROM 0x312E: adapter for planes_setup_ab: places plane B at its parallax position */
void plane_setup_parallax_callback(void *ctx, int x, int y) { plane_setup_parallax_scroll((uint32_t)(uintptr_t)ctx, x, y); }
