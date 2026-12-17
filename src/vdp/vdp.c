#include "vdp.h"
#include <string.h>

/* C only: software VDP (hardware emulation of the port): reset */
void vdp_init(Vdp *v) { memset(v, 0, sizeof *v); v->reg[15] = 2; }

/* C only: software VDP: screen width */
int vdp_width(const Vdp *v)  { return (v->reg[12] & 1) ? 320 : 256; }
/* C only: software VDP: screen height */
int vdp_height(const Vdp *v) { return (v->reg[1] & 8) ? 240 : 224; }

/* C only: software VDP: writes a word to VRAM */
static void put_word(Vdp *v, uint16_t w)
{
    uint32_t a = v->addr & 0xFFFF;
    switch (v->code & 0x0F) {
    case 1: /* VRAM write */
        if (a & 1) w = (uint16_t)((w >> 8) | (w << 8));
        a &= ~1u;
        v->vram[a] = (uint8_t)(w >> 8); v->vram[(a + 1) & 0xFFFF] = (uint8_t)w;
        break;
    case 3: v->cram[(v->addr >> 1) & 63] = w & 0x0EEE; break;
    case 5: if (((v->addr >> 1) & 63) < 40) v->vsram[(v->addr >> 1) & 63] = w & 0x7FF; break;
    default: break;
    }
}

/* C only: software VDP: performs a DMA */
static void dma_run(Vdp *v)
{
    uint32_t len = v->reg[19] | (v->reg[20] << 8);
    uint32_t src = ((uint32_t)(v->reg[23] & 0x7F) << 17) | ((uint32_t)v->reg[22] << 9) | ((uint32_t)v->reg[21] << 1);
    int mode = v->reg[23] >> 6;
    if (len == 0) len = 0x10000;
    if (mode <= 1) {            /* 68k -> VDP */
        while (len--) {
            uint16_t w = v->dma_read ? v->dma_read(v->dma_ctx, src) : 0;
            put_word(v, w);
            v->addr += v->reg[15]; src += 2;
        }
    } else if (mode == 2) {     /* VRAM fill: wait for data write */
        v->dma_fill_pending = 1;
    } else {                    /* VRAM copy */
        uint32_t s = src & 0xFFFF;
        while (len--) { v->vram[v->addr & 0xFFFF] = v->vram[s & 0xFFFF]; s++; v->addr += v->reg[15]; }
    }
}

/* C only: software VDP: control port */
void vdp_write_ctrl(Vdp *v, uint16_t w)
{
    if (v->pending) {
        v->pending = 0;
        v->code = (uint8_t)(((v->first >> 14) & 3) | ((w >> 2) & 0x3C));
        v->addr = (uint32_t)(v->first & 0x3FFF) | ((uint32_t)(w & 3) << 14);
        if ((v->code & 0x20) && (v->reg[1] & 0x10)) dma_run(v);
    } else if ((w & 0xC000) == 0x8000) {
        v->reg[(w >> 8) & 0x1F] = (uint8_t)w;
    } else {
        v->pending = 1; v->first = w;
        v->code = (uint8_t)((w >> 14) & 3);
        v->addr = (v->addr & 0xC000) | (w & 0x3FFF);
    }
}

/* C only: software VDP: data port */
void vdp_write_data(Vdp *v, uint16_t w)
{
    v->pending = 0;
    if (v->dma_fill_pending) {
        uint32_t len = v->reg[19] | (v->reg[20] << 8); if (!len) len = 0x10000;
        v->dma_fill_pending = 0;
        put_word(v, w); v->addr += v->reg[15];     /* first write is a normal word */
        while (len--) { v->vram[v->addr & 0xFFFF] = (uint8_t)(w >> 8); v->addr += v->reg[15]; }
        return;
    }
    put_word(v, w);
    v->addr += v->reg[15];
}

/* C only: software VDP: CRAM colour to host colour */
uint32_t vdp_color(uint16_t c)
{
    static const uint8_t lv[8] = {0, 36, 73, 109, 146, 182, 219, 255};
    return 0xFF000000u | ((uint32_t)lv[(c >> 1) & 7] << 16) | ((uint32_t)lv[(c >> 5) & 7] << 8) | lv[(c >> 9) & 7];
}

/* shadow / highlight mode (reg 0x0C bit 3): channel level c (0..7) is drawn as 2c (normal), c (shadow) or c+7 (highlight) of 14 */
/* C only: software VDP: shadow and highlight colours */
static uint32_t color_sh(uint16_t c, int mode)   /* mode 0 shadow, 1 normal, 2 highlight */
{
    if (mode == 1) return vdp_color(c);
    int add = mode == 2 ? 7 : 0;
    int r = ((c >> 1) & 7) + add, g = ((c >> 5) & 7) + add, b = ((c >> 9) & 7) + add;
    return 0xFF000000u | ((uint32_t)(r * 255 / 14) << 16) | ((uint32_t)(g * 255 / 14) << 8) | (uint32_t)(b * 255 / 14);
}

/* ---------------------------------------------------------------- renderer */

static const int plane_dim[4] = {32, 64, 32 /*invalid*/, 128};

/* C only: software VDP: one pixel of a tile */
static uint8_t tile_pixel(const Vdp *v, uint16_t ent, int px, int py)
{
    int tile = ent & 0x7FF;
    if (ent & 0x1000) py = 7 - py;
    if (ent & 0x0800) px = 7 - px;
    uint8_t b = v->vram[(tile * 32 + py * 4 + (px >> 1)) & 0xFFFF];
    return (px & 1) ? (b & 15) : (b >> 4);
}

/* returns palette index (0 = transparent) and priority via *pri, pal via *pal */
/* C only: software VDP: one pixel of a scroll plane */
static int plane_pixel(const Vdp *v, int base, int cw, int ch, int x, int y, int *pri, int *pal)
{
    int tx = (x >> 3) % cw, ty = (y >> 3) % ch;
    uint32_t o = (uint32_t)(base + (ty * cw + tx) * 2) & 0xFFFF;
    uint16_t ent = (uint16_t)((v->vram[o] << 8) | v->vram[(o + 1) & 0xFFFF]);
    *pri = ent >> 15; *pal = (ent >> 13) & 3;
    return tile_pixel(v, ent, x & 7, y & 7);
}

typedef struct { int x, y, w, h, attr, link; } Spr;

/* C only: software VDP: draws a frame */
void vdp_render(const Vdp *v, uint32_t *out)
{
    int W = vdp_width(v), H = vdp_height(v);
    int h40 = (v->reg[12] & 1) != 0;
    int baseA = (v->reg[2] & 0x38) << 10, baseB = (v->reg[4] & 7) << 13;
    int sat   = (v->reg[5] & (h40 ? 0x7E : 0x7F)) << 9;
    int hsb   = (v->reg[13] & 0x3F) << 10;
    int cw = plane_dim[v->reg[16] & 3], ch = plane_dim[(v->reg[16] >> 4) & 3];
    int hmode = v->reg[11] & 3, vmode = (v->reg[11] >> 2) & 1;
    int display = (v->reg[1] & 0x40) != 0;
    uint32_t backdrop = vdp_color(v->cram[(v->reg[7] & 0x3F)]);
    int maxspr = h40 ? 80 : 64, perline = h40 ? 20 : 16, pixlimit = h40 ? 320 : 256;

    for (int line = 0; line < H; line++) {
        uint32_t *dst = out + line * W;
        if (v->hint_cb && (v->reg[0] & 0x10) && line > 0 && line % (v->reg[10] + 1) == 0) v->hint_cb(v->hint_ctx);   /* fires before the line after the counter expired */
        if (!display) { for (int x = 0; x < W; x++) dst[x] = vdp_color(v->cram[v->reg[7] & 0x3F]); continue; }

        /* horizontal scroll */
        int hsA = 0, hsB = 0, hi = 0;
        if (hmode == 0) hi = 0; else if (hmode == 2) hi = (line & ~7) * 4; else hi = line * 4;
        if (hmode != 1) {
            hsA = (int16_t)((v->vram[(hsb + hi) & 0xFFFF] << 8) | v->vram[(hsb + hi + 1) & 0xFFFF]) & 0x3FF;
            hsB = (int16_t)((v->vram[(hsb + hi + 2) & 0xFFFF] << 8) | v->vram[(hsb + hi + 3) & 0xFFFF]) & 0x3FF;
        }

        /* sprites on this line: collect (in link order) up to limit, then draw back to front */
        uint8_t spri[VDP_MAX_W], spal[VDP_MAX_W], spix[VDP_MAX_W];
        memset(spix, 0, (size_t)W);
        {
            Spr list[20]; int n = 0, idx = 0, count = 0, overflow = 0;
            do {
                int o = (sat + idx * 8) & 0xFFFF;
                Spr s;
                s.y = (((v->vram[o] << 8) | v->vram[o + 1]) & 0x3FF) - 128;
                int sz = v->vram[(o + 2) & 0xFFFF];
                s.w = ((sz >> 2) & 3) + 1; s.h = (sz & 3) + 1;
                s.link = v->vram[(o + 3) & 0xFFFF] & 0x7F;
                s.attr = (v->vram[(o + 4) & 0xFFFF] << 8) | v->vram[(o + 5) & 0xFFFF];
                s.x = (((v->vram[(o + 6) & 0xFFFF] << 8) | v->vram[(o + 7) & 0xFFFF]) & 0x1FF) - 128;
                if (line >= s.y && line < s.y + s.h * 8) {
                    if (n < perline) list[n++] = s; else overflow = 1;
                }
                idx = s.link; count++;
            } while (idx != 0 && idx < maxspr && count < maxspr);
            (void)overflow;
            int pixused = 0, masked = 0;
            /* hardware renders sprites in list order; earlier ones win. Draw in reverse so earlier overwrite. */
            int budget[20];
            for (int i = 0; i < n; i++) { budget[i] = list[i].w * 8; }
            for (int i = 0; i < n; i++) { pixused += budget[i]; if (pixused > pixlimit) budget[i] -= pixused - pixlimit; if (budget[i] < 0) budget[i] = 0; }
            (void)masked;
            /* x==0 masking: a sprite with x == -128 masks lower-priority (later) sprites on this line */
            int maskfrom = n;
            for (int i = 0; i < n; i++) if (list[i].x == -128 && i > 0) { maskfrom = i; break; }
            for (int i = (maskfrom < n ? maskfrom : n) - 1; i >= 0; i--) {
                const Spr *s = &list[i];
                int ry = line - s->y; int vf = (s->attr >> 12) & 1, hf = (s->attr >> 11) & 1;
                int tile0 = s->attr & 0x7FF;
                int pal = (s->attr >> 13) & 3, pr = (s->attr >> 15) & 1;
                int drawn = 0;
                for (int cx = 0; cx < s->w; cx++) {
                    int col = hf ? (s->w - 1 - cx) : cx;
                    int row = vf ? (s->h - 1 - (ry >> 3)) : (ry >> 3);
                    int tile = (tile0 + col * s->h + row) & 0x7FF;
                    int py = ry & 7; if (vf) py = 7 - py;
                    for (int px = 0; px < 8; px++, drawn++) {
                        if (drawn >= budget[i]) goto next_spr;
                        int sx = s->x + cx * 8 + px;
                        if (sx < 0 || sx >= W) continue;
                        int ppx = hf ? 7 - px : px;
                        uint8_t b = v->vram[(tile * 32 + py * 4 + (ppx >> 1)) & 0xFFFF];
                        int c = (ppx & 1) ? (b & 15) : (b >> 4);
                        if (c) { spix[sx] = (uint8_t)c; spal[sx] = (uint8_t)pal; spri[sx] = (uint8_t)pr; }
                    }
                }
                next_spr:;
            }
        }

        for (int x = 0; x < W; x++) {
            /* vertical scroll */
            int vsA, vsB;
            if (vmode) { int c = (x >> 4) * 2; vsA = v->vsram[c % 40] & 0x3FF; vsB = v->vsram[(c + 1) % 40] & 0x3FF; }
            else       { vsA = v->vsram[0] & 0x3FF; vsB = v->vsram[1] & 0x3FF; }
            int priA, palA, priB, palB;
            int ca = plane_pixel(v, baseA, cw, ch, (x - hsA) & (cw * 8 - 1), (line + vsA) & (ch * 8 - 1), &priA, &palA);
            int cb = plane_pixel(v, baseB, cw, ch, (x - hsB) & (cw * 8 - 1), (line + vsB) & (ch * 8 - 1), &priB, &palB);
            uint32_t col = backdrop;
            if (!(v->reg[0x0C] & 0x08)) {
                /* back to front */
                if (cb && !priB) col = vdp_color(v->cram[palB * 16 + cb]);
                if (ca && !priA) col = vdp_color(v->cram[palA * 16 + ca]);
                if (spix[x] && !spri[x]) col = vdp_color(v->cram[spal[x] * 16 + spix[x]]);
                if (cb && priB) col = vdp_color(v->cram[palB * 16 + cb]);
                if (ca && priA) col = vdp_color(v->cram[palA * 16 + ca]);
                if (spix[x] && spri[x]) col = vdp_color(v->cram[spal[x] * 16 + spix[x]]);
            } else {
                /* shadow/highlight: low priority layers are shadowed, high priority ones normal; palette 3 colours
                 * 14 / 15 of a sprite are "operators" that lighten / darken what is below (UNVERIFIED against hardware) */
                uint16_t cr = v->cram[0];
                int hi = 0;                                     /* top layer has priority: drawn at normal intensity */
                int sprop = spix[x] && spal[x] == 3 && (spix[x] == 14 || spix[x] == 15);
                if (cb && !priB) { cr = v->cram[palB * 16 + cb]; hi = 0; }
                if (ca && !priA) { cr = v->cram[palA * 16 + ca]; hi = 0; }
                if (spix[x] && !spri[x] && !sprop) { cr = v->cram[spal[x] * 16 + spix[x]]; hi = 0; }
                if (cb && priB) { cr = v->cram[palB * 16 + cb]; hi = 1; }
                if (ca && priA) { cr = v->cram[palA * 16 + ca]; hi = 1; }
                if (spix[x] && spri[x] && !sprop) { cr = v->cram[spal[x] * 16 + spix[x]]; hi = 1; }
                int mode = hi ? 1 : 0;
                if (sprop) mode = spix[x] == 14 ? (mode == 0 ? 1 : 2) : 0;
                col = color_sh(cr, mode);
            }
            dst[x] = col;
        }
    }
}
