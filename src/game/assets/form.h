/* FORM/SEGA screen images (ROM loader 0x7A924 form_load_sega, chunk finder 0x7AA6E, chunk handlers 0x7A9B4..0x7AA68 / 0x7ABBE..0x7AD6C).
 * A form is a list of chunks TLHD (header), CMAP (palette), BODY (4bpp tiles), TILE (nametable cells). The caller says what to do with them
 * through FormTargets (the original passes a key/value list in a1: key 0x11 = palette destination, 0x13 = nametable position, 0x14 = nametable RAM
 * destination, 0x15 = draw the nametable). Chunks flagged compressed with the old LZ scheme (bit 31 of the tag) are not used by any ROM form and
 * are rejected. */
#ifndef FORM_H
#define FORM_H
#include <stdint.h>
#include <stddef.h>
#include "gfx/plane.h"

typedef struct FormTargets {
    uint16_t       *palette;         /* key 0x11: colours are copied here at the TLHD colour index; NULL = skip the CMAP chunk */
    int             skip_tiles;      /* key 0x15: do not process the TILE chunk (default: the cells are drawn into the plane nametable in VRAM) */
    int             has_position;    /* key 0x13: draw at cell (x, y) of the plane */
    uint16_t        x, y;
    uint16_t       *tile_ram;        /* key 0x14: write the cells here (plane-sized array) instead of VRAM */
} FormTargets;

typedef struct FormInfo { uint16_t width, height; uint8_t first_colour; } FormInfo;

/* Loads the form at `data` into the plane: BODY tiles go to VRAM (allocated through the resident asset table, the address becomes plane->tag),
 * CMAP/TILE as selected by `targets`. Returns 0, or -1 when `data` is not a FORM/SEGA. */
int form_load(const uint8_t *data, const FormTargets *targets, Plane *plane, FormInfo *info);
/* BHC3 block in the ROM -> decompressed -> form_load (ROM 0x9A40). */
int form_load_bhc3(uint32_t rom_offset, const FormTargets *targets, Plane *plane);
/* ROM 0x7AA6E: finds a chunk; returns its data (after the 8 byte header) and size, or NULL. */
const uint8_t *form_find_chunk(const uint8_t *data, const char tag[4], uint32_t *size);
/* ROM 0xABAA: plays one frame of an ANIM chunk (data = chunk data after the 8 byte header): the frame table at the start holds 6 byte entries
 * {u32 offset, u16 words}; the words are a stream of "negative n = skip n cells" and "positive n = n cells follow" (tile numbers relative to the
 * BODY upload, as in TILE). The cells are written into the plane nametable in VRAM. */
void form_anim_draw_frame(const uint8_t *anim_data, unsigned frame, const Plane *plane);
/* ROM 0x7AAD0 / 0x7AC18 for a stand-alone BODY chunk (header "BODY", size, tile data): allocates VRAM through the asset cache, uploads once, returns the address. */
uint16_t form_body_load(const uint8_t *chunk);
#endif
