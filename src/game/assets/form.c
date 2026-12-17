#include "assets/form.h"
#include "assets/bhc3.h"
#include "core/heap.h"
#include "gfx/vram.h"
#include "game.h"
#include <string.h>

enum { CMAP_MAX_BYTES = 0x80, TILE_BYTES = 32 };

/* reads a big endian long */
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
/* reads a big endian word */
static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

/* ROM 0x7AA6E; the FORM body (after "FORM", size, "SEGA") is searched */
const uint8_t *form_find_chunk(const uint8_t *data, const char tag[4], uint32_t *size) {
    uint32_t remaining; const uint8_t *p;
    if (!data || memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "SEGA", 4) != 0) return NULL;
    remaining = be32(data + 4);
    if (remaining < 4) return NULL;
    remaining -= 4; p = data + 12;
    while (remaining >= 8) {
        uint32_t len = be32(p + 4);
        if (memcmp(p, tag, 4) == 0) { if (size) *size = len; return p + 8; }
        if (len + 8 > remaining) break;
        p += 8 + len; remaining -= 8 + len;
    }
    return NULL;
}

/* ROM 0x7AC9C: writes words to VRAM (the original writes longs) */
static void vram_write_words(uint16_t addr, const uint8_t *src, uint32_t words) {
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(addr));
    while (words--) { hw_vdp_data(be16(src)); src += 2; }
}

/* ROM 0x7ABBE chunk_cmap_copy */
static void load_cmap(const uint8_t *p, uint32_t size, const FormInfo *fi, const FormTargets *t) {
    uint32_t i, n = size > CMAP_MAX_BYTES ? CMAP_MAX_BYTES : size;
    if (t->palette) { for (i = 0; i < n / 2; i++) t->palette[fi->first_colour + i] = be16(p + i * 2); return; }
    hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_CRAM_W(fi->first_colour * 2));
    for (i = 0; i < n / 2; i++) hw_vdp_data(be16(p + i * 2));
}

/* ROM 0x7AC18 chunk_body_load: tiles are uploaded once per source (resident asset table) */
static void load_body(const uint8_t *p, uint32_t size, Plane *plane) {
    VramAsset a = vram_asset_acquire(p, (uint16_t)size);
    if (a.address == VRAM_NONE) hw_fatal("form: no VRAM for tiles");
    if (!a.already_loaded) vram_write_words((uint16_t)a.address, p, size / 2);
    plane->tag = (uint16_t)a.address;
}

/* ROM 0x7ACD2 form_chunk_tile_nametable: cells get the tile number of the BODY upload added */
static void load_tile(const uint8_t *p, const FormInfo *fi, const FormTargets *t, const Plane *plane) {
    uint16_t base = (uint16_t)(plane->tag >> 5), stride = plane->width_cells, x, y;
    uint32_t pos = t->has_position ? (uint32_t)t->y * stride + t->x : 0;
    for (y = 0; y < fi->height; y++) {
        if (t->tile_ram) {
            for (x = 0; x < fi->width; x++, p += 2) t->tile_ram[pos + (uint32_t)y * stride + x] = (uint16_t)(be16(p) + base);
        } else {
            hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(plane->nametable + (pos + (uint32_t)y * stride) * 2));
            for (x = 0; x < fi->width; x++, p += 2) hw_vdp_data((uint16_t)(be16(p) + base));
        }
    }
}

/* ROM 0x7A924 */
int form_load(const uint8_t *data, const FormTargets *targets, Plane *plane, FormInfo *info) {
    uint32_t size; const uint8_t *c; FormInfo fi = { 0, 0, 0 };
    if (!data || memcmp(data, "FORM", 4) != 0 || be32(data + 4) == 0 || memcmp(data + 8, "SEGA", 4) != 0) return -1;
    if ((c = form_find_chunk(data, "TLHD", &size)) != NULL) { fi.width = be16(c); fi.height = be16(c + 2); fi.first_colour = c[8]; }
    if (targets->palette && (c = form_find_chunk(data, "CMAP", &size)) != NULL) load_cmap(c, size, &fi, targets);
    if ((c = form_find_chunk(data, "BODY", &size)) != NULL) load_body(c, size, plane);
    if (!targets->skip_tiles && (c = form_find_chunk(data, "TILE", &size)) != NULL) load_tile(c, &fi, targets, plane);
    if (info) *info = fi;
    return 0;
}

/* ROM 0x9A40 heap_fn_009A40 */
int form_load_bhc3(uint32_t rom_offset, const FormTargets *targets, Plane *plane) {
    size_t len = rom32(rom_offset + 4); uint8_t *buf = heap_alloc(len); int r;
    if (!buf) return -1;
    r = bhc3_decompress(g_rom, g_rom_len, rom_offset, buf, len) ? form_load(buf, targets, plane, NULL) : -1;
    heap_free(buf);
    return r;
}

/* ROM 0xABAA */
void form_anim_draw_frame(const uint8_t *anim, unsigned frame, const Plane *plane) {
    const uint8_t *e = anim + frame * 6, *p = anim + be32(e); int32_t left = be16(e + 4);
    uint16_t addr = plane->nametable, base = (uint16_t)(plane->tag >> 5);
    while (left > 0) {
        int16_t n = (int16_t)be16(p); p += 2; left--;
        if (n < 0) { addr = (uint16_t)(addr - 2 * n); continue; }
        hw_vdp_ctrl(0x8F02); hw_vdp_ctrl32(VDP_CMD_VRAM_W(addr));
        addr = (uint16_t)(addr + 2 * n); left -= n;
        for (; n > 0; n--, p += 2) hw_vdp_data((uint16_t)(be16(p) + base));
    }
}

/* ROM 0x7AAD0 / 0x7AC18 for a stand-alone BODY chunk (header "BODY", size, tile data): allocates VRAM through the asset cache, uploads once,
 * returns the address. */
uint16_t form_body_load(const uint8_t *chunk) {
    Plane tmp = { 0 };
    load_body(chunk + 8, be32(chunk + 4), &tmp);
    return tmp.tag;
}
