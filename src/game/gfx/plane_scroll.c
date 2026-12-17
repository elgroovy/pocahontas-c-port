/* Plane map streaming, ROM 0x75340 .. 0x75C2C.
 * A plane shows a window of a larger map. When the position changes the strips of tiles that entered the window are produced by the
 * plane's filler callbacks and written into the nametable ring. Nametable position of a map pixel p (x axis): p - x - hscroll, kept by
 * hscroll -= dx; the same for y with vscroll += dy. */
#include <stdint.h>
#include <string.h>
#include "plane.h"
#include "../hw.h"
#include "../state.h"

enum { STRIP_MAX = 80 };

/* wraps a coordinate into the map */
static int wrap_axis(int v, int lo, int hi) {                    /* divs + swap: remainder keeps the sign of the dividend */
    int span = hi - lo, r = (v - lo) % span;
    if (r < 0) r += span;
    return (int16_t)(r + lo);
}

/* Writes `count` words (from the filler) at nametable offset `addr` with the given VRAM stride. */
/* fills a strip and writes it to the nametable */
static void strip_write(const Plane *p, PlaneFillFn fill, uint16_t addr, int stride, int tx, int ty, int count) {
    uint16_t buf[STRIP_MAX];
    int i;
    (void)p;
    if (count <= 0 || count > STRIP_MAX) return;
    fill((Plane *)p, buf, tx, ty, count);
    hw_vdp_ctrl((uint16_t)(0x8F00 | stride)); hw_vdp_ctrl32(VDP_CMD_VRAM_W(addr));
    for (i = 0; i < count; i++) hw_vdp_data(buf[i]);
    hw_vdp_ctrl(0x8F02);
}

/* ROM 0x7568C: d4/d5 nametable pixel x/y, d6/d7 map pixel x/y, d3 length in pixels along the strip. */
static void column_strip_emit(Plane *p, int d4, int d5, int d6, int d7, int d3) {
    int w = p->width_cells, h = p->height_cells, d1 = h * 8, d2, first;
    d4 &= w * 8 - 8; d5 &= h * 8 - 8;
    d3 &= ~7; d6 &= ~7; d7 &= ~7;
    d2 = d5 + d3 - d1;
    if (d2 >= 0) {
        d3 -= d2; first = d3; d3 = d2;                         /* exg: first chunk up to the nametable end, rest wraps to row 0 */
        strip_write(p, p->fill_column, (uint16_t)(p->nametable + 2 * ((d5 >> 3) * w + ((d4 >> 3) & (w - 1)))), w * 2, d6 >> 3, d7 >> 3, first >> 3);
        d5 = 0; d7 += first;
    }
    if (d3 >= 8)
        strip_write(p, p->fill_column, (uint16_t)(p->nametable + 2 * ((d5 >> 3) * w + ((d4 >> 3) & (w - 1)))), w * 2, d6 >> 3, d7 >> 3, d3 >> 3);
}

static void column_strip_clip_lo(Plane *p, int d4, int d5, int d6, int d7, int d3) {      /* ROM 0x75662 */
    int d0 = (int16_t)(d7 - p->min_y);
    if (d0 < 0) {
        d7 -= d0; d5 -= d0; d3 += d0;
        if (p->wrap_y) {
            column_strip_emit(p, d4, d5, d6, d7, d3);
            d7 = p->max_y + d0; d5 += d0; d3 = -d0;
        }
    }
    column_strip_emit(p, d4, d5, d6, d7, d3);
}

/* ROM 0x75608: d4 nametable x px, d6 map x px; *dyc is the saved pending dy of the caller (stack word 4(sp)). */
static void column_strip_clip(Plane *p, int d4, int d6, int *dyc) {
    int d7 = plane_y_px(p) - 8 - *dyc, d5 = p->vscroll - 8 - *dyc, d3, d0;
    if (*dyc < 0) *dyc += 8; else if ((uint16_t)*dyc >= 8) *dyc -= 8;
    d3 = p->view_h + 0x18;
    d0 = d7 + d3 - p->max_y;
    if (d0 >= 0) {
        d3 -= d0;
        if (p->wrap_y) {
            column_strip_clip_lo(p, d4, d5, d6, d7, d3);
            d7 = p->min_y; d5 += d3; d3 = d0;
        }
    }
    column_strip_clip_lo(p, d4, d5, d6, d7, d3);
}

static void row_strip_emit(Plane *p, int d4, int d5, int d6, int d7, int d3) {                /* ROM 0x757E0 */
    int w = p->width_cells, h = p->height_cells, d1 = w * 8, d2, first;
    d5 &= h * 8 - 8; d4 &= w * 8 - 8;
    d3 &= ~7; d6 &= ~7; d7 &= ~7;
    d2 = d4 + d3 - d1;
    if (d2 >= 0) {
        d3 -= d2; first = d3; d3 = d2;
        strip_write(p, p->fill_row, (uint16_t)(p->nametable + 2 * ((d5 >> 3) * w + ((d4 >> 3) & (w - 1)))), 2, d6 >> 3, d7 >> 3, first >> 3);
        d4 = 0; d6 += first;
    }
    if (d3 >= 8)
        strip_write(p, p->fill_row, (uint16_t)(p->nametable + 2 * ((d5 >> 3) * w + ((d4 >> 3) & (w - 1)))), 2, d6 >> 3, d7 >> 3, d3 >> 3);
}

/* ROM 0x757A0: the lower map edge */
static void row_strip_clip_lo(Plane *p, int d4, int d5, int d6, int d7, int d3) {
    int d0 = (int16_t)(d6 - p->min_x);
    if (d0 < 0) {
        d6 -= d0; d4 -= d0; d3 += d0;
        if (p->wrap_x) {
            row_strip_emit(p, d4, d5, d6, d7, d3);
            d6 = p->max_x + d0; d4 += d0; d3 = -d0;
        }
    }
    row_strip_emit(p, d4, d5, d6, d7, d3);
}

/* ROM 0x75744: d5 nametable y px, d7 map y px; *dxc is the saved pending dx. */
static void row_strip_clip(Plane *p, int d5, int d7, int *dxc) {
    int d6 = plane_x_px(p) - 8, d4 = -p->hscroll - 8, d3, d0;
    d6 -= *dxc; d4 -= *dxc;
    if (*dxc < 0) *dxc += 8; else if ((uint16_t)*dxc >= 8) *dxc -= 8;
    d3 = p->view_w + 0x18;
    d0 = d6 + d3 - p->max_x;
    if (d0 >= 0) {
        d3 -= d0;
        if (p->wrap_x) {
            row_strip_clip_lo(p, d4, d5, d6, d7, d3);
            d6 = p->min_x; d4 += d3; d3 = d0;
        }
    }
    row_strip_clip_lo(p, d4, d5, d6, d7, d3);
}

/* ROM 0x753EA / 0x75440: new x / y with the map limits applied (a wrapping axis moves the reference position instead). */
static int clamp_x(Plane *p) {
    int d0 = plane_x_px(p), d1;
    if (p->wrap_x) {
        d1 = p->max_x - p->min_x;
        if (d0 < p->min_x) { p->prev_x = (int16_t)(p->prev_x + d1); return d0 + d1; }
        if (d0 >= p->max_x) { p->prev_x = (int16_t)(p->prev_x - d1); return d0 - d1; }
        return d0;
    }
    if (d0 < p->min_x) d0 = p->min_x;
    d1 = d0 + p->view_w;
    if (d1 > p->max_x) d0 -= d1 - p->max_x;
    return d0;
}
/* ROM 0x75440: new y with the map limits applied */
static int clamp_y(Plane *p) {
    int d0 = plane_y_px(p), d1;
    if (p->wrap_y) {
        d1 = p->max_y - p->min_y;
        if (d0 < p->min_y) { p->prev_y = (int16_t)(p->prev_y + d1); return d0 + d1; }
        if (d0 >= p->max_y) { p->prev_y = (int16_t)(p->prev_y - d1); return d0 - d1; }
        return d0;
    }
    if (d0 < p->min_y) d0 = p->min_y;
    d1 = d0 + p->view_h;
    if (d1 > p->max_y) d0 -= d1 - p->max_y;
    return d0;
}

/* ROM 0x75496 plane_scroll_x_update (+ the y half at 0x7555A): emits one 8 pixel strip per 8 scrolled pixels. */
static void scroll_update(Plane *p) {
    int dxc = p->pending_x, dyc = p->pending_y, d6, d7;
    int x = plane_x_px(p), y = plane_y_px(p);
    if (p->pending_x >= 0) {
        while ((uint16_t)p->pending_x >= 8) {
            int ok = 1;
            d6 = (int16_t)(x - p->pending_x + p->view_w + 8);
            if ((uint16_t)d6 >= (uint16_t)p->max_x) {
                if (p->wrap_x) d6 = wrap_axis(d6, p->min_x, p->max_x); else ok = 0;
            }
            if (ok) column_strip_clip(p, -p->hscroll + p->view_w + 8 - p->pending_x, d6, &dyc);
            p->pending_x -= 8;
        }
    } else {
        while (p->pending_x < 0) {
            int ok = 1;
            d6 = (int16_t)(x - p->pending_x - 8);
            if (d6 < p->min_x) {
                if (p->wrap_x) d6 = wrap_axis(d6, p->min_x, p->max_x); else ok = 0;
            }
            if (ok) column_strip_clip(p, -p->hscroll - 8 - p->pending_x, d6, &dyc);
            p->pending_x += 8;
        }
    }
    if (p->pending_y >= 0) {
        while ((uint16_t)p->pending_y >= 8) {
            int ok = 1;
            d7 = (int16_t)(y + p->view_h + 8 - p->pending_y);
            if ((uint16_t)d7 >= (uint16_t)p->max_y) {
                if (p->wrap_y) d7 = wrap_axis(d7, p->min_y, p->max_y); else ok = 0;
            }
            if (ok) row_strip_clip(p, p->vscroll + 8 - p->pending_y + p->view_h, d7, &dxc);
            p->pending_y -= 8;
        }
    } else {
        for (;;) {
            int ok = 1;
            d7 = (int16_t)(y - 8 - p->pending_y);
            if (d7 < p->min_y) {
                if (p->wrap_y) d7 = wrap_axis(d7, p->min_y, p->max_y); else ok = 0;
            }
            if (ok) row_strip_clip(p, p->vscroll - 8 - p->pending_y, d7, &dxc);
            p->pending_y += 8;
            if (p->pending_y >= 0) break;
        }
    }
}

/* C only: default row filler: blank cells */
static void fill_nop(Plane *p, uint16_t *out, int tx, int ty, int count) { (void)p; (void)tx; (void)ty; memset(out, 0, (size_t)count * 2); }

void plane_view_init(Plane *p, int view_w, int view_h) {      /* ROM 0x75340 */
    gs.plane_scroll_frozen = 0;                                  /* flag -0x571E */
    p->view_w = (int16_t)view_w; p->view_h = (int16_t)view_h;
    p->prev_x = (int16_t)(plane_x_px(p) & ~7); p->prev_y = (int16_t)(plane_y_px(p) & ~7);
    p->hscroll = p->vscroll = 0; p->pending_x = p->pending_y = 0; p->wrap_x = p->wrap_y = 0;
    if (!p->fill_column) p->fill_column = fill_nop;
    if (!p->fill_row) p->fill_row = fill_nop;
}

static void plane_scroll_step(Plane *p) {                       /* ROM 0x753A0 */
    int d0 = clamp_x(p);
    plane_set_x_px(p, d0);
    d0 -= p->prev_x; p->pending_x = (int16_t)(p->pending_x + d0); p->hscroll = (int16_t)(p->hscroll - d0);
    d0 = clamp_y(p);
    plane_set_y_px(p, d0);
    d0 -= p->prev_y; p->pending_y = (int16_t)(p->pending_y + d0); p->vscroll = (int16_t)(p->vscroll + d0);
    scroll_update(p);
    p->prev_x = plane_x_px(p); p->prev_y = plane_y_px(p);
}

static void wrap_x_now(Plane *p) {                              /* ROM 0x75B0C */
    int d0 = plane_x_px(p), d1 = p->max_x - p->min_x;
    if (d0 < p->min_x) { p->prev_x = (int16_t)(p->prev_x + d1); plane_set_x_px(p, d0 + d1); }
    else if (d0 >= p->max_x) { p->prev_x = (int16_t)(p->prev_x - d1); plane_set_x_px(p, d0 - d1); }
}
static void wrap_y_now(Plane *p) {                              /* ROM 0x75B44: the ROM stores the span, not the wrapped value, in y */
    int d0 = plane_y_px(p), d1 = p->max_y - p->min_y;
    if (d0 < p->min_y) { p->prev_y = (int16_t)(p->prev_y + d1); plane_set_y_px(p, d1); }
    else if (d0 >= p->max_y) { p->prev_y = (int16_t)(p->prev_y - d1); plane_set_y_px(p, d1); }
}

void plane_fill_view(Plane *p) {                                /* ROM 0x7591C */
    int16_t sx = plane_x_px(p), sy = plane_y_px(p), s2a = p->prev_x, s2c = p->prev_y;
    int col0 = (uint16_t)sx >> 3, row0 = (uint16_t)sy >> 3;
    int rows = ((p->view_h + 7) >> 3) + 1, cols = (p->view_w + 7) >> 3, i;
    uint16_t nt = p->nametable;
    for (i = 0; i <= cols; i++, nt += 2) {
        int px = (col0 + i) * 8, py = row0 * 8, h = rows * 8, d7 = 0;
        plane_set_x_px(p, px); plane_set_y_px(p, py);
        wrap_x_now(p); wrap_y_now(p);
        px = plane_x_px(p); py = plane_y_px(p);
        if (py + h > p->max_y) {
            int n = (p->max_y - py) >> 3;
            strip_write(p, p->fill_column, nt, p->width_cells * 2, px >> 3, py >> 3, n);
            d7 = n * p->width_cells * 2;
            h = h - p->max_y + py; py = p->min_y;
        }
        strip_write(p, p->fill_column, (uint16_t)(nt + d7), p->width_cells * 2, px >> 3, py >> 3, h >> 3);
    }
    plane_set_x_px(p, sx); plane_set_y_px(p, sy); p->prev_x = s2a; p->prev_y = s2c;
}

void plane_setup(Plane *p, int x, int y, int view_w, int view_h) {   /* ROM 0x758E8 */
    plane_set_x_px(p, x); plane_set_y_px(p, y);
    plane_view_init(p, view_w, view_h);
    plane_fill_view(p);
}

/* RAM -0x6814/-0x6810 (gs.camera_x/y) are plane A's x/y words: they are copied in and out around the step. */
void planes_scroll_update(void) {                               /* ROM 0x75C10 */
    Plane *a = &planes[PLANE_A];
    if (gs.plane_scroll_frozen) return;
    plane_set_x_px(a, gs.camera_x); plane_set_y_px(a, gs.camera_y);
    plane_scroll_step(a);
    gs.camera_x = plane_x_px(a); gs.camera_y = plane_y_px(a);
    plane_scroll_step(&planes[PLANE_B]);
}

void planes_setup_ab(int view_w, int view_h, int ax, int ay, int bx, int by, PlaneSetupFn callback, void *ctx) {   /* ROM 0x7589C */
    Plane *a = &planes[PLANE_A], *b = &planes[PLANE_B];
    if (callback) callback(ctx, ax, ay);
    plane_set_x_px(a, ax); plane_set_y_px(a, ay); plane_set_x_px(b, bx); plane_set_y_px(b, by);
    plane_view_init(a, view_w, view_h); plane_view_init(b, view_w, view_h);
    plane_fill_view(a); plane_fill_view(b);
    gs.camera_x = (int16_t)ax; gs.camera_y = (int16_t)ay;
}
