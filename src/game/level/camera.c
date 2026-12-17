/* Plane B backgrounds and the camera region system (ROM 0x31E0 camera_scroll_update, region init routines 0x3598 / 0x3676 / 0x351C, filler
 * routines 0x3808..0x3912, palette swap 0x34C0).
 * The camera list is a decision tree on the camera centre (positive word = y threshold, negative = -x threshold, followed by a relative jump) that ends in a
 * region record (0x8000 marker). A region says which background plane B shows (an asset + init routine), its palette, the parallax factors (8.8) and
 * whether the planes are swapped. Plane B follows the camera scaled by the parallax factors. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "level.h"
#include "tile_stream.h"
#include "../game.h"
#include "../assets/form.h"
#include "../core/frame_task.h"
#include "../gfx/palette.h"
#include "../gfx/plane.h"

enum { INIT_FORM = 0x3598, INIT_BLOCKS = 0x3676, BODY_MAX = 0x1900, TRANSITION_X = 0x342E, TRANSITION_Y = 0x3478 };

typedef struct {
    uint32_t region;            /* -0x6E6E: record of the active region */
    uint32_t limits;            /* -0x6E66: list that narrows plane B's x range */
    uint32_t palette_set;       /* -0x6E7A: palette set held by the active region */
    uint16_t palette_line;      /* -0x6E76 */
    int16_t  off_x, off_y;      /* -0x6E5E / -0x6E5C: transition offsets, decay by 8 per frame */
    int16_t  target_x, target_y;/* -0x6E5A / -0x6E58: previous plane B target */
    int16_t  thr_x, thr_y;      /* -0x6E62 / -0x6E60: thresholds of the active region */
    uint8_t  first, dir_x, dir_y;  /* -0x6E53 / -0x6E55 / -0x6E56 */
} CameraState;
static CameraState cam;

typedef struct { uint32_t map; uint32_t blocks; uint16_t map_stride, block_stride; } BMap;
static BMap bmap;

/* ROM 0x2060 / 0x20C6 clear the held set */
uint32_t camera_region_record(void) { return cam.region; }
uint16_t camera_palette_line(void) { return cam.palette_line; }

void level_palette_reset(void) { cam.palette_set = 0; cam.palette_line = 0; }

/* ROM 0x34C0 level_palette_swap: releases the held palette set and acquires the new one (0 = none). */
void level_palette_swap(uint32_t set) {
    if (cam.palette_set) palette_refcount_release_direct(cam.palette_set, cam.palette_line);
    if (set) {
        uint16_t line = palette_set_acquire_direct(set, 0);
        if (line != 0xFFFF) { cam.palette_set = set; cam.palette_line = line; return; }
    }
    cam.palette_line = 0; cam.palette_set = 0;
}

/* ---- plane B fillers -------------------------------------------------------------------------------------------------------------------- */
/* adds the tile base to a non empty tile word */
static uint16_t tile_add(uint16_t w, unsigned base) { return (w & 0x7FF) ? (uint16_t)(w + base) : w; }
/* tile base of plane B with its palette line */
static unsigned b_tile_base(const Plane *p) { return (unsigned)((p->tag >> 5) | cam.palette_line); }

static void b_fill_direct_column(Plane *p, uint16_t *out, int tx, int ty, int count) {    /* ROM 0x3808: plain 2D map of tile words */
    uint32_t a = bmap.map + (uint32_t)tx * 2 + (uint32_t)ty * bmap.block_stride;
    unsigned base = b_tile_base(p);
    int n = 0;
    while (count-- > 0) { out[n++] = tile_add(rom16(a), base); a += bmap.block_stride; }
}
static void b_fill_direct_row(Plane *p, uint16_t *out, int tx, int ty, int count) {       /* ROM 0x384E */
    uint32_t a = bmap.map + (uint32_t)tx * 2 + (uint32_t)ty * bmap.block_stride;
    unsigned base = b_tile_base(p);
    int n = 0;
    while (count-- > 0) { out[n++] = tile_add(rom16(a), base); a += 2; }
}
static void b_fill_blocks_column(Plane *p, uint16_t *out, int tx, int ty, int count) {    /* ROM 0x3892: 4x4 tile blocks addressed by word offsets */
    int x = tx & 3, y = ty & 3, rows = 4 - y, n = 0, d2 = count;
    uint32_t cell = bmap.map + (uint32_t)((int)(int16_t)(ty >> 2) * (int16_t)bmap.map_stride + (tx >> 2) * 2);
    uint32_t a;
    unsigned base = b_tile_base(p);
    if (!count) return;
    a = bmap.blocks + (int16_t)rom16(cell) + (uint16_t)(y * bmap.block_stride) + x * 2;
    for (;;) {
        d2 -= rows; if (d2 < 0) { rows += d2; d2 = 0; }
        while (rows-- > 0) { out[n++] = tile_add(rom16(a) & 0x9FFF, base); a += bmap.block_stride; }
        if (!d2) break;
        cell += bmap.map_stride;
        a = bmap.blocks + (int16_t)rom16(cell) + x * 2; rows = 4;
    }
}
static void b_fill_blocks_row(Plane *p, uint16_t *out, int tx, int ty, int count) {       /* ROM 0x3912 */
    int x = tx & 3, y = ty & 3, cols = 4 - x, n = 0, d2 = count;
    uint32_t cell = bmap.map + (uint32_t)((int)(int16_t)(ty >> 2) * (int16_t)bmap.map_stride + (tx >> 2) * 2);
    uint32_t row = (uint16_t)(y * bmap.block_stride), a;
    unsigned base = b_tile_base(p);
    if (!count) return;
    a = bmap.blocks + (int16_t)rom16(cell) + row + x * 2;
    for (;;) {
        d2 -= cols; if (d2 < 0) { cols += d2; d2 = 0; }
        while (cols-- > 0) { out[n++] = tile_add(rom16(a) & 0x9FFF, base); a += 2; }
        if (!d2) break;
        cell += 2;
        a = bmap.blocks + (int16_t)rom16(cell) + row; cols = 4;
    }
}
static void b_fill_zero(Plane *p, uint16_t *out, int tx, int ty, int count) { (void)p; (void)tx; (void)ty; while (count-- > 0) *out++ = 0; }   /* ROM 0x358A */

/* ---- plane B region initialisation ------------------------------------------------------------------------------------------------------ */
/* wraps a position into the map span */
static int wrap_pos(int v, int span, int lo) { int r; if (span <= 0) return v; r = (v - lo) % span; return r + lo; }

/* ROM 0x378A: common end of the init routines. (cx,cy) = requested centre, (px,py) = wrapped plane position. */
static void b_place(Plane *b, int cx, int cy, int px, int py) {
    cam.target_x = (int16_t)((cx & ~7) + (plane_x_px(b) & 7)); cam.target_y = (int16_t)((cy & ~7) + (plane_y_px(b) & 7));
    plane_set_x_px(b, (px & ~7) | (plane_x_px(b) & 7)); plane_set_y_px(b, (py & ~7) | (plane_y_px(b) & 7));
    b->prev_x = (int16_t)((px & ~7) | (b->prev_x & 7)); b->prev_y = (int16_t)((py & ~7) | (b->prev_y & 7));
}

static void b_init_default(int x, int y) {                           /* ROM 0x351C plane_b_init_default */
    Plane *b = &planes[PLANE_B];
    plane_set_x_px(b, x); plane_set_y_px(b, y);
    b->prev_x = (int16_t)(x & ~7); b->prev_y = (int16_t)(y & ~7);
    cam.target_x = (int16_t)x; cam.target_y = (int16_t)y;
    b->pending_x = b->pending_y = 0; b->min_x = b->min_y = 0; b->max_x = b->max_y = 0x7FF0;
    b->fill_column = b->fill_row = b_fill_zero; b->view_w = 0x140; b->view_h = 0xE0;
    b->hscroll = (int16_t)(b->hscroll & ~7); b->vscroll = (int16_t)(b->vscroll & ~7);
    cam.limits = 0;
}

static void b_init_form(uint32_t asset, int d0, int d1) {            /* ROM 0x3598: FORM with BODY (tiles), TILE (map) and TLHD (size) chunks */
    Plane *b = &planes[PLANE_B];
    const uint8_t *form = g_rom + asset;
    uint32_t size; const uint8_t *body = form_find_chunk(form, "BODY", &size), *tile = form_find_chunk(form, "TILE", NULL), *hdr = form_find_chunk(form, "TLHD", NULL);
    int px, py, span;
    if (!body || !tile || !hdr) { fprintf(stderr, "camera: region asset 0x%X lacks a chunk\n", asset); return; }
    if (size > BODY_MAX) size = BODY_MAX;
    tile_stream_queue_upload(b->tag, (uint32_t)(body - g_rom), size);
    bmap.map = (uint32_t)(tile - g_rom);
    bmap.block_stride = (uint16_t)(rom16((uint32_t)(hdr - g_rom)) * 2);
    b->max_y = (int16_t)(rom16((uint32_t)(hdr - g_rom) + 2) * 8); b->max_x = (int16_t)(rom16((uint32_t)(hdr - g_rom)) * 8);
    b->min_x = b->min_y = 0;
    b->fill_column = b_fill_direct_column; b->fill_row = b_fill_direct_row;
    cam.limits = 0;
    px = wrap_pos(d0, b->max_x - b->min_x, b->min_x); if (px < b->min_x) px += b->max_x - b->min_x;
    py = wrap_pos(d1, b->max_y - b->min_y, b->min_y); (void)span;
    b_place(b, d0, d1, px, py);
}

static void b_init_blocks(uint32_t desc, int d0, int d1) {           /* ROM 0x3676: block map with a list of x limits */
    Plane *b = &planes[PLANE_B];
    uint32_t tiles = rom32(desc + 8), a2;
    uint32_t size = rom32(tiles - 4);
    int d3 = 0, d4, d5 = 0, px, py, applied;
    if (size > BODY_MAX) size = BODY_MAX;
    tile_stream_queue_upload(b->tag, tiles, size);
    bmap.map = rom32(desc); bmap.blocks = rom32(desc + 4);
    b->max_x = (int16_t)rom16(desc + 0x10); b->max_y = (int16_t)rom16(desc + 0x12);
    bmap.map_stride = rom16(desc + 0xE); bmap.block_stride = rom16(desc + 0xC);
    b->min_x = b->min_y = 0;
    b->fill_column = b_fill_blocks_column; b->fill_row = b_fill_blocks_row;
    d4 = b->max_x - b->min_x;
    a2 = rom32(desc + 0x14); cam.limits = a2;
    applied = (int16_t)rom16(a2) >= 0;
    for (;;) {
        if (!applied) {
            int16_t key = (int16_t)rom16(a2);
            if (key < 0 || d0 <= key - 0x10) break;
        }
        applied = 0;
        d3 = (int16_t)rom16(a2); b->min_x = (int16_t)rom16(a2 + 2); b->max_x = (int16_t)rom16(a2 + 4);
        d4 = b->max_x - b->min_x; d5 = b->min_x;
        if ((int16_t)rom16(a2 + 6) >= 0 && d0 > (int16_t)rom16(a2 + 6) - 0x130) { b->max_x = (int16_t)rom16(a2 + 0xA); d4 = b->max_x - b->min_x; }
        a2 += 6;
    }
    px = (d4 > 0 ? ((d0 - d3) % d4 + (((d0 - d3) % d4) < 0 ? d4 : 0)) : d0) + d5;
    py = (b->max_y - b->min_y) > 0 ? d1 % (b->max_y - b->min_y) : d1;
    b_place(b, d0, d1, px, py);
}

/* ---- the per frame region logic --------------------------------------------------------------------------------------------------------- */
/* 16 bit absolute value */
static int absw(int v) { int16_t w = (int16_t)v; return w < 0 ? -w : w; }   /* sub.w / neg.w on 16 bits */

static void camera_scroll_task(FrameTask *t);
void camera_scroll_update(void) { camera_scroll_task(NULL); }

static void camera_scroll_task(FrameTask *t) {                       /* ROM 0x31E0 camera_scroll_update */
    Plane *a = &planes[PLANE_A], *b = &planes[PLANE_B];
    int d0 = plane_x_px(a), d1 = plane_y_px(a), d2, d3, d4 = 0xA0, d5 = 0x70, ref_x, ref_y;
    uint32_t p = gs.camera_list, rec;
    int transition;
    (void)t;
    if (d0 < a->min_x) d0 = a->min_x;
    if (d0 + a->view_w > a->max_x) d0 -= d0 + a->view_w - a->max_x;
    if (d1 < a->min_y) d1 = a->min_y;
    if (d1 + a->view_h > a->max_y) d1 -= d1 + a->view_h - a->max_y;
    cam.dir_x = (uint8_t)((int16_t)(a->prev_x - d0) < 0); cam.dir_y = (uint8_t)((int16_t)(a->prev_y - d1) < 0);
    d2 = d3 = -0x8000;
    d0 += 0xA0; d1 += 0x70;
    for (;;) {                                                       /* walk the decision tree */
        int16_t w = (int16_t)rom16(p); p += 2;
        if (w >= 0) { if (d1 <= w) p += 2; else { d5 = d3 = w; p += (int16_t)rom16(p); } }
        else if ((uint16_t)w == 0x8000) break;
        else if ((uint16_t)w == 0x8001) { d4 = (int16_t)rom16(p); d5 = (int16_t)rom16(p + 2); p += (int16_t)rom16(p + 4); break; }
        else { int lim = -w; if (d0 <= lim) p += 2; else { d2 = d4 = lim; p += (int16_t)rom16(p); } }
    }
    rec = p; ref_x = d2; ref_y = d3;
    {
        int cx = d0, cy = d1;
        int sx = ((d0 - d4) * (int16_t)rom16(rec + 0x1E)) >> 8, sy = ((d1 - d5) * (int16_t)rom16(rec + 0x20)) >> 8;
        if (rec != cam.region) {
            int n2, o2, n3, o3;
            b->wrap_x = b->wrap_y = 1;                                /* ROM 0x32BC: plane B wraps from now on, so a wrapped position is kept */
            if (rom32(rec)) fprintf(stderr, "camera: region hook 0x%X is not ported\n", rom32(rec));
            level_palette_swap(rom32(rec + 0xC));
            n2 = absw(ref_x - cx); o2 = absw(cam.thr_x - cx); n3 = absw(ref_y - cy); o3 = absw(cam.thr_y - cy);
            (void)o2; (void)o3;
            {   /* the transition kind decides which axis gets an offset (ROM 0x32F6..0x330C) */
                unsigned u2 = (uint16_t)n2, u3 = (uint16_t)n3, u4 = (uint16_t)absw(cam.thr_x - cx), u5 = (uint16_t)absw(cam.thr_y - cy);
                if (u3 < u2) transition = (u3 < u4 || u5 < u4) ? TRANSITION_Y : TRANSITION_X;
                else if (u5 > u2) transition = TRANSITION_X;
                else transition = (u3 < u4 || u5 < u4) ? TRANSITION_Y : TRANSITION_X;
            }
            if (transition == TRANSITION_X) {
                cam.off_y = 0;
                if (cam.first) { cam.first = 0; cam.off_x = 0; }
                else if ((uint16_t)(int16_t)rom16(rec + 0x1E) < 0x100) {
                    int off = (0x140 * (0x100 - (int16_t)rom16(rec + 0x1E))) >> 8;
                    cam.off_x = (int16_t)(cam.dir_x ? -(off + 8) : off);
                } else cam.off_x = 0;
            } else {
                cam.off_x = 0;
                if (cam.first) { cam.first = 0; cam.off_y = 0; }
                else if ((uint16_t)(int16_t)rom16(rec + 0x20) < 0x100) {
                    int off = (0xE0 * (0x100 - (int16_t)rom16(rec + 0x20))) >> 8;
                    cam.off_y = (int16_t)(cam.dir_y ? -off : off);
                } else cam.off_y = 0;
            }
            cam.region = rec;
            if (rom32(rec + 8) == 0) b_init_default(sx + cam.off_x, sy + cam.off_y);
            else if (rom32(rec + 0x18) == INIT_FORM) b_init_form(rom32(rec + 8), sx + cam.off_x, sy + cam.off_y);
            else b_init_blocks(rom32(rec + 8), sx + cam.off_x, sy + cam.off_y);
            gs.plane_swap = rom8(rec + 0x1D);
        } else if (cam.limits) {                                      /* ROM 0x3352: narrow plane B's x range along the limits list */
            uint32_t l = cam.limits;
            int x = sx - 0xA0;
            if ((int16_t)rom16(l) >= 0) {
                int first = 1;
                for (;;) {
                    if (!first) { int16_t k = (int16_t)rom16(l); if (k < 0 || x <= k - 0x90) break; }
                    first = 0;
                    b->min_x = (int16_t)rom16(l + 2); b->max_x = (int16_t)rom16(l + 4);
                    if ((int16_t)rom16(l + 6) >= 0 && x > (int16_t)rom16(l + 6) - 0x1F0) b->max_x = (int16_t)rom16(l + 0xA);
                    l += 6;
                }
            }
        }
        cam.thr_x = (int16_t)ref_x; cam.thr_y = (int16_t)ref_y;
        {
            int tx = sx + cam.off_x, ty = sy + cam.off_y;            /* plane B follows its target */
            plane_set_x_px(b, plane_x_px(b) + (tx - cam.target_x)); plane_set_y_px(b, plane_y_px(b) + (ty - cam.target_y));
            cam.target_x = (int16_t)tx; cam.target_y = (int16_t)ty;
        }
    }
    if (cam.off_x > 0) { cam.off_x -= 8; if (cam.off_x < 0) cam.off_x = 0; } else if (cam.off_x < 0) { cam.off_x += 8; if (cam.off_x > 0) cam.off_x = 0; }
    if (cam.off_y > 0) { cam.off_y -= 8; if (cam.off_y < 0) cam.off_y = 0; } else if (cam.off_y < 0) { cam.off_y += 8; if (cam.off_y > 0) cam.off_y = 0; }
    planes_scroll_update();
}

void camera_scroll_init(uint32_t camera_list_rom) {                  /* ROM 0x3154 */
    Plane *b = &planes[PLANE_B];
    gs.camera_list = camera_list_rom;
    frame_task_register(sizeof(FrameTask), 0x4000, camera_scroll_task);
    memset(&cam, 0, sizeof cam);
    camera_scroll_restart();
}

/* ROM 0x3178: forgets the active region and draws plane B anew for the camera's position */
void camera_scroll_restart(void) {
    Plane *b = &planes[PLANE_B];
    cam.first = 0xFF; cam.region = 0; cam.target_x = cam.target_y = 0;
    plane_set_x_px(b, 0); plane_set_y_px(b, 0);
    b->prev_x = b->prev_y = 0; b->hscroll = b->vscroll = 0; b->pending_x = b->pending_y = 0;
    cam.thr_x = (int16_t)0x8000; cam.thr_y = (int16_t)0x8000;
    b->view_w = 0x140; b->view_h = 0xE0;
    camera_scroll_task(NULL);
    plane_view_init(b, 0x140, 0xE0);
    plane_fill_view(b);
}
