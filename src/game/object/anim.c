#include "object/anim.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "game.h"

enum { TILE_RANGES_MAX = 16, ATTR_HFLIP = 0x800, ATTR_VFLIP = 0x1000, ATTR_FLIP_KEEP = 0x9FFF, PALETTE_LINE_MASK = 0x6000,
       SCREEN_BIAS = 0x80, VRAM_UNIT_SHIFT = 5 };

typedef struct TileRange { uint32_t start, end; const uint8_t *host; } TileRange;
static TileRange ranges[TILE_RANGES_MAX];
static unsigned  n_ranges;

/* Tile data of frames may live in decompressed (RAM) blocks: such ROM ranges are registered with a host pointer (ROM 0x1FD2 loader). */
void anim_tile_range_register(uint32_t rom_start, uint32_t rom_end, const uint8_t *host) {
    if (n_ranges >= TILE_RANGES_MAX) hw_fatal("anim_tile_range_register: table full");
    ranges[n_ranges].start = rom_start; ranges[n_ranges].end = rom_end; ranges[n_ranges].host = host; n_ranges++;
}
/* C only: forgets the host copies of depacked blocks */
void anim_tile_range_clear(void) { n_ranges = 0; }
/* drops the host copy of a freed block */
void anim_tile_range_unregister(uint32_t rom_start) {
    unsigned i;
    for (i = 0; i < n_ranges; i++) if (ranges[i].start == rom_start) { ranges[i] = ranges[--n_ranges]; return; }
}

/* C only: host pointer for a ROM or depacked tile address */
static const uint8_t *tile_source(uint32_t addr) {
    unsigned i;
    for (i = 0; i < n_ranges; i++) if (addr >= ranges[i].start && addr < ranges[i].end) return ranges[i].host + (addr - ranges[i].start);
    if (addr >= g_rom_len) hw_fatal("anim tile source outside ROM");
    return g_rom + addr;
}

/* True when the point (origin + offset - camera) lies inside the animation's visibility box (ROM 0x76008 / 0x75C8E tests). */
int anim_box_visible(uint32_t anim, int16_t x, int16_t y) {
    return x > (int16_t)rom16(anim + ANIM_BOX_X0) && x < (int16_t)rom16(anim + ANIM_BOX_X1)
        && y > (int16_t)rom16(anim + ANIM_BOX_Y0) && y < (int16_t)rom16(anim + ANIM_BOX_Y1);
}

/* ROM 0x76438..0x7645A: the palette half of the acquire (also used by the per-frame refresh at 0x75CE4). */
uint16_t anim_palette_acquire(uint32_t anim, uint8_t *flags_or) {
    uint16_t line = palette_set_acquire(rom8(anim + ANIM_PALETTE_SLOT), 0);     /* the original passes a leftover register as "skip write"; 0 = write */
    *flags_or = line != PALETTE_LINE_NONE ? SPRITE_ACTOR_PALETTE : 0;
    return (uint16_t)(line & PALETTE_LINE_MASK);                                /* PALETTE_LINE_NONE (0xFFFF) yields line 3, as the original */
}

/* ROM 0x763F6 */
uint16_t anim_resources_acquire(uint32_t anim, uint8_t *flags_or) {
    unsigned frames = rom16(anim), i, words = 0; int32_t vram; uint16_t tile;
    *flags_or = 0;
    for (i = 0; i < frames; i++) {
        uint32_t rec = rom32(anim + ANIM_ENTRIES + i * ANIM_ENTRY_SIZE) & 0xFFFFFF;
        unsigned w = rom16(rec + ANIM_RECORD_WORDS);
        if (w > words) words = w;
    }
    if (words == 0) return ANIM_TILE_ATTR_NONE;
    vram = vram_block_alloc((uint16_t)(words * 2));
    if (vram == VRAM_NONE) hw_fatal("anim_resources_acquire: out of VRAM");     /* the original executes an illegal instruction */
    tile = (uint16_t)((uint32_t)vram >> VRAM_UNIT_SHIFT);
    return (uint16_t)(tile | anim_palette_acquire(anim, flags_or));
}

/* ROM 0x7649C */
void anim_resources_release(SpriteActorData *a) {
    if (a->flags & SPRITE_ACTOR_PALETTE) {
        a->flags &= (uint8_t)~SPRITE_ACTOR_PALETTE;
        palette_set_release(rom8(a->anim + ANIM_PALETTE_SLOT));
    }
    if (a->tile_attr != ANIM_TILE_ATTR_NONE) {
        vram_block_free((uint16_t)(a->tile_attr << VRAM_UNIT_SHIFT));
        a->tile_attr = ANIM_TILE_ATTR_NONE;
    }
}

/* ROM 0x75DC4 (the original splits DMAs that cross a 128 KB bus boundary; the host-pointer queue does not need to) */
void anim_frame_upload(uint32_t entry, uint16_t tile_attr) {
    uint32_t rec = rom32(entry) & 0xFFFFFF;
    uint32_t src = rom32(rec + ANIM_RECORD_TILE_SRC); unsigned words = rom16(rec + ANIM_RECORD_WORDS);
    if (!words) return;
    dma_queue_add_bytes(DMA_VRAM, (uint16_t)(tile_attr << VRAM_UNIT_SHIFT), tile_source(src & 0xFFFFFF), (uint16_t)words);
}

/* Copies one box list (ROM 0x762A6 / 0x76346). Each box: x, y, size word; mirrored when the frame is flipped. size is the box extent. */
static unsigned copy_boxes(uint32_t list, uint16_t attr, int16_t wx, int16_t wy, uint16_t *out, unsigned used, int8_t *last_out, int negate_size) {
    unsigned n = rom16(list) + 1, i; uint32_t p = list + 2;
    int hf = (attr & ATTR_HFLIP) != 0, vf = (attr & ATTR_VFLIP) != 0;
    *last_out = (int8_t)rom8(list + 1);
    for (i = 0; i < n && used + 3 <= OWNER_BOX_WORDS; i++, p += 6) {
        int16_t bx = (int16_t)rom16(p), by = (int16_t)rom16(p + 2); uint16_t sz = rom16(p + 4);
        int16_t w = (int8_t)(sz >> 8), h = (int8_t)(sz & 0xFF);
        out[used++] = (uint16_t)(hf ? wx - w - bx : wx + bx);
        out[used++] = (uint16_t)(vf ? wy - by - h : wy + by);
        out[used++] = negate_size ? (uint16_t)-(int16_t)sz : sz;
    }
    return used;
}

/* ROM 0x760B6 */
void anim_emit_frame(const SpriteActorData *a, OwnerState *owner) {
    uint32_t entry = a->frame_entry; uint16_t attr; int16_t x, y; int16_t ox, oy; unsigned used = 0; uint32_t rec;
    attr = (uint16_t)((owner->base_attr & ATTR_FLIP_KEEP) + a->tile_attr);
    if (rom8(entry) & ANIM_ENTRY_FLIP) attr ^= ATTR_HFLIP;
    x = (int16_t)(a->offset_x + gs.actor_origin_x); y = (int16_t)(a->offset_y + gs.actor_origin_y);
    owner->hitbox_last = -1; owner->hurtbox_last = -1;
    if (rom16(entry + ANIM_ENTRY_HITBOXES))  used = copy_boxes(entry + rom16(entry + ANIM_ENTRY_HITBOXES), attr, x, y, owner->boxes, used, &owner->hitbox_last, 0);
    if (rom16(entry + ANIM_ENTRY_HURTBOXES)) used = copy_boxes(entry + rom16(entry + ANIM_ENTRY_HURTBOXES), attr, x, y, owner->boxes, used, &owner->hurtbox_last, 1);
    ox = (int8_t)rom8(entry + ANIM_ENTRY_OFFSET_X); oy = (int8_t)rom8(entry + ANIM_ENTRY_OFFSET_Y);
    x = (int16_t)((attr & ATTR_HFLIP) ? x - ox : x + ox); y = (int16_t)((attr & ATTR_VFLIP) ? y - oy : y + oy);
    x = (int16_t)(x + SCREEN_BIAS - gs.camera_x); y = (int16_t)(y + SCREEN_BIAS - gs.camera_y);
    rec = rom32(entry) & 0xFFFFFF;
    sprite_emit_parts(rec, x, y, attr);
}
