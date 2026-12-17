/* Scroll planes and VDP layout (ROM 0x79788 vdp_layout_set, 0x79642 plane_fn_079642, 0x104C scroll_registers_update, 0xFBE vram_clear,
 * 0x796A2 / 0x796BE VRAM/VSRAM clears). Two scrolling planes (A at RAM -0x6836, B at -0x67F0) and the window (-0x67AA).
 * Further plane state (map streaming, 0x75334..0x75C2C plane_*) is added when the level code is ported. */
#ifndef PLANE_H
#define PLANE_H
#include <stdint.h>

enum { PLANE_A, PLANE_B, PLANE_WINDOW, PLANE_COUNT };

struct Plane;
typedef void (*PlaneFillFn)(struct Plane *p, uint16_t *out, int tx, int ty, int count);

typedef struct Plane {
    uint16_t width_cells;       /* +0: nametable width in cells (0x40) */
    uint16_t height_cells;      /* +2 (0x20) */
    uint16_t nametable;         /* +4: VRAM address of the nametable */
    uint16_t tag;               /* +6: 0xFFFF = no map loaded */
    int32_t  x, y;              /* +0x22, +0x26: position, 16.16 fixed point (pixels in the high word) */
    int16_t  hscroll;           /* +0x32: value written to the horizontal scroll table */
    int16_t  vscroll;           /* +0x34: value written to VSRAM */
    /* scroll engine state (ROM 0x75340..0x75C2C, see plane_scroll.c) */
    PlaneFillFn fill_column;    /* +0x1A: writes `count` nametable words of map column tx starting at map row ty */
    PlaneFillFn fill_row;       /* +0x1E: same for a map row */
    void    *user;              /* per-plane map data of the filler (+0x8/+0xC/+0x14/+0x16 in the ROM) */
    int16_t  prev_x, prev_y;    /* +0x2A/+0x2C: position the nametable was last brought up to date for */
    int16_t  pending_x, pending_y; /* +0x2E/+0x30: scrolled pixels whose strips are still to be emitted */
    int16_t  min_x, min_y, max_x, max_y; /* +0x36/+0x38/+0x3A/+0x3C: map extent in pixels */
    int16_t  view_w, view_h;    /* +0x3E/+0x40 */
    uint8_t  wrap_x, wrap_y;    /* +0x44/+0x45: the map repeats */
} Plane;

extern Plane planes[PLANE_COUNT];

/* ROM 0x79788: layout = 5 words {sprite table, hscroll table, plane A, plane B, window} VRAM addresses; programs VDP registers 5, 0xD, 2, 4, 3. */
void plane_layout_set(const uint16_t layout[5]);
void plane_layout_set_rom(uint32_t rom_addr);
/* ROM 0x79642 + 0xFAE: default VDP registers and plane sizes after a layout change. */
void plane_defaults(void);
void plane_reset_scroll(void);                    /* the plane clears of screen_setup (0xF7A..0xFAA) */
void scroll_registers_update(void);               /* ROM 0x104C: writes the scroll tables of the frame */
void vdp_vram_clear(void);                        /* ROM 0xFBE vram_clear / 0x796A2: zero all 64 KB */
void vdp_vsram_clear(void);                       /* ROM 0x796BE */

/* Integer pixel position (the word at ROM +0x22 / +0x26; the fraction lives in the low word). */
static inline int16_t plane_x_px(const Plane *p) { return (int16_t)(p->x >> 16); }
static inline int16_t plane_y_px(const Plane *p) { return (int16_t)(p->y >> 16); }
static inline void plane_set_x_px(Plane *p, int v) { p->x = (int32_t)(((uint32_t)(uint16_t)v << 16) | ((uint32_t)p->x & 0xFFFFu)); }
static inline void plane_set_y_px(Plane *p, int v) { p->y = (int32_t)(((uint32_t)(uint16_t)v << 16) | ((uint32_t)p->y & 0xFFFFu)); }

/* ROM 0x75340 .. 0x75C2C: map streaming (gfx/plane_scroll.c). The original queued the strips in an update list and DMA'd it
 * (0x75B7C); here each strip is written to VRAM at once with the same nametable addresses. */
void plane_view_init(Plane *p, int view_w, int view_h);                 /* 0x75340 */
void plane_fill_view(Plane *p);                                         /* 0x7591C: fill the visible area of the nametable */
void plane_setup(Plane *p, int x, int y, int view_w, int view_h);       /* 0x758E8 (without the prepare callback) */
void planes_scroll_update(void);
/* ROM 0x7589C: both planes; callback(ctx, x, y) runs first (loads the background of plane A), then positions are set from ax/ay and bx/by, views initialised and filled. */
typedef void (*PlaneSetupFn)(void *ctx, int x, int y);
void planes_setup_ab(int view_w, int view_h, int ax, int ay, int bx, int by, PlaneSetupFn callback, void *ctx);                                        /* 0x75C10 */
#endif
