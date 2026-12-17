/* Animation helpers shared by every object type that shows ROM sprite animations (prefix anim_):
 * VRAM/palette resources of an animation (ROM 0x763F6, 0x7649C), frame emission with hit/hurt boxes (0x760B6, 0x762A6, 0x76346) and the
 * tile upload of a frame. Animation header: +0 frame count, +2 x0, +4 y0, +6 x1, +8 y1 (visibility box), +0xA palette slot, entries of
 * 10 bytes from +0xC: {u8 duration|0x80 flip, u24 frame record, u16 hit box list, u16 hurt box list, i8 x offset, i8 y offset}. */
#ifndef ANIM_H
#define ANIM_H
#include <stdint.h>
#include "object/owner_state.h"
#include "object/object_data.h"

enum {
    ANIM_FRAME_COUNT = 0, ANIM_BOX_X0 = 2, ANIM_BOX_Y0 = 4, ANIM_BOX_X1 = 6, ANIM_BOX_Y1 = 8, ANIM_PALETTE_SLOT = 0xA, ANIM_ENTRIES = 0xC,
    ANIM_ENTRY_DURATION = 0, ANIM_ENTRY_HITBOXES = 4, ANIM_ENTRY_HURTBOXES = 6, ANIM_ENTRY_OFFSET_X = 8, ANIM_ENTRY_OFFSET_Y = 9,
    ANIM_DURATION_MASK = 0x7F, ANIM_DURATION_JUMP = 0x7F, ANIM_ENTRY_FLIP = 0x80,
    ANIM_RECORD_TILE_SRC = 2, ANIM_RECORD_WORDS = 6, ANIM_TILE_ATTR_NONE = 0xFFFF
};

static inline uint32_t anim_entry_addr(uint32_t anim, unsigned frame) { return anim + ANIM_ENTRIES + frame * 10u; }

/* Tile data of frames may live in decompressed (RAM) blocks: such ROM ranges are registered with a host pointer (ROM 0x1FD2 loader). */
void anim_tile_range_register(uint32_t rom_start, uint32_t rom_end, const uint8_t *host);
void anim_tile_range_unregister(uint32_t rom_start);
void anim_tile_range_clear(void);

/* True when the point (origin + offset - camera) lies inside the animation's visibility box (ROM 0x76008 / 0x75C8E tests). */
int  anim_box_visible(uint32_t anim, int16_t x, int16_t y);

/* ROM 0x763F6: reserves VRAM for the largest frame and the animation's palette. Returns the tile/palette word for SpriteActorData.tile_attr
 * (ANIM_TILE_ATTR_NONE when the animation has no tiles) and the flag bits to OR into SpriteActorData.flags (SPRITE_ACTOR_PALETTE). */
uint16_t anim_resources_acquire(uint32_t anim, uint8_t *flags_or);
uint16_t anim_palette_acquire(uint32_t anim, uint8_t *flags_or);   /* palette part only; returns the line bits (0x6000 mask) */
/* ROM 0x7649C: gives palette and VRAM back (clears flag bit 1 and sets tile_attr to ANIM_TILE_ATTR_NONE). */
void     anim_resources_release(SpriteActorData *a);

/* ROM 0x75DC4..: queues the DMA of the frame's tiles into the VRAM block of tile_attr. */
void     anim_frame_upload(uint32_t entry, uint16_t tile_attr);

/* ROM 0x760B6 sprite_emit_frame: emits the sprites of the frame entry at the actor position (origin + offset), merging owner attributes,
 * and copies the frame's hit and hurt boxes into the owner. */
void     anim_emit_frame(const SpriteActorData *a, OwnerState *owner);
#endif
