/* ROM 0x747C6 bhc3_decompress (code reader: bhc3_read_code). Format: "BHC3", u32 out_len, u32 comp_len, u8 flags (bits 0-2 = literal index width w),
 * u8 n0 + n0-byte literal table, then three length-prefixed code tables (literal-run lengths, match distances, match lengths) and a
 * bitstream read BACKWARDS from the end (longs, MSB first, sentinel-terminated), output written backwards. */
#include "assets/bhc3.h"
#include <string.h>

typedef struct { const uint8_t *d; size_t pos; uint32_t v; int pending; } BitRd;

/* big endian long */
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* loads the next long of the bit stream, read backwards */
static void refill(BitRd *r) {
    uint32_t l;
    r->pos -= 4; l = rd32(r->d + r->pos);
    r->v = (l << 1) | 1; r->pending = (int)(l >> 31) + 1;      /* the first bit comes from the carry of the first long */
}
/* one bit of the stream */
static int bit(BitRd *r) {
    uint32_t out;
    if (r->pending) { int b = r->pending - 1; r->pending = 0; return b; }
    out = r->v >> 31; r->v <<= 1;
    if (r->v == 0) { uint32_t l; r->pos -= 4; l = rd32(r->d + r->pos); out = l >> 31; r->v = (l << 1) | 1; }
    return (int)out;
}
/* n bits */
static uint32_t bits(BitRd *r, int n) { uint32_t v = 0; while (n--) v = (v << 1) | (uint32_t)bit(r); return v; }

/* variable-length code: tab = repeated {width, extra_bits, code_hi, code_lo} entries */
/* ROM 0x7497C: decodes a variable length count from a table */
static uint32_t code_value(BitRd *r, const uint8_t *tab) {
    uint32_t d5 = 0, d3 = 0, d1 = 0, v = 1; size_t i = 0; int extra;
    for (;;) {
        uint32_t n = tab[i];
        if (n) {
            uint32_t m;
            d1 += n; d3 = ((d5 << n) | bits(r, (int)n)) & 0xFFFF; d5 = d3;
            m = d1 & 15; d3 = ((d3 >> m) | (d3 << (16 - m))) & 0xFFFF;      /* ror.w d1,d3 */
        }
        if (d3 == (uint32_t)(tab[i + 2] << 8 | tab[i + 3])) break;
        i += 4;
    }
    extra = tab[i + 1];
    while (extra--) v = (v << 1) | (uint32_t)bit(r);
    return v;
}

/* ROM 0x747C6: depacks a BHC3 block */
size_t bhc3_decompress(const uint8_t *rom, size_t rom_len, size_t off, uint8_t *out, size_t out_cap) {
    size_t out_len, comp_len, p, a1; int w; const uint8_t *t0, *tab[3]; unsigned l0, k; BitRd r;
    if (off + 16 > rom_len || memcmp(rom + off, "BHC3", 4)) return 0;
    out_len = rd32(rom + off + 4); comp_len = rd32(rom + off + 8);
    if (out_len > out_cap) return 0;
    w = rom[off + 12] & 7; l0 = rom[off + 13]; p = off + 14; t0 = rom + p; p += l0;
    for (k = 0; k < 3; k++) {
        size_t l;
        if (p + 2 > rom_len) return 0;
        l = (size_t)rom[p] << 8 | rom[p + 1]; p += 2; tab[k] = rom + p; p += l;
    }
    if (p + comp_len > rom_len) return 0;
    r.d = rom; r.pos = p + comp_len; refill(&r);
    a1 = out_len;
    while (a1 > 0) {
        if (bit(&r)) {                                   /* literal run */
            uint32_t run = code_value(&r, tab[0]);
            while (run-- && a1 > 0) {
                if (w != 7 && bit(&r)) out[--a1] = t0[bits(&r, w)];
                else out[--a1] = (uint8_t)bits(&r, 8);
            }
        } else {                                         /* match */
            uint32_t dist = code_value(&r, tab[1]), len = code_value(&r, tab[2]);
            if (dist == 0 || a1 + dist > out_len) return 0;
            while (len-- && a1 > 0) { out[a1 - 1] = out[a1 - 1 + dist]; a1--; }
        }
    }
    return out_len;
}
