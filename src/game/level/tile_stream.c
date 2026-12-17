#include <string.h>
#include "tile_stream.h"
#include "../game.h"
#include "../gfx/dma.h"
#include "../gfx/palette.h"

enum { QUEUE_MAX = 32, REGION_SIZE = 14, SOURCE_SIZE = 10, VRAM_AREA = 0x8000 };

typedef struct { unsigned source; uint16_t dest; uint16_t bytes; uint32_t src; } Job;

static uint32_t regions, sources, base_rom;
static uint16_t vram_base;
static unsigned region_count;
static uint8_t  cur[TILE_STREAM_SOURCES], prev[TILE_STREAM_SOURCES];
static uint16_t dest_of[TILE_STREAM_SOURCES];        /* RAM -0x78A2 */
static uint16_t tile_base[TILE_STREAM_SOURCES];      /* RAM -0x76A2 */
static uint32_t palette_of[TILE_STREAM_SOURCES];     /* RAM -0x74A2 */
static Job queue[QUEUE_MAX];
static unsigned queue_len;

/* the in-view flag of a source (RAM -0x7C62) */
int tile_stream_in_view(unsigned source) { return cur[source % TILE_STREAM_SOURCES] != 0; }

/* VRAM address of a streamed tile source */
uint16_t tile_stream_dest(unsigned source) { return dest_of[source % TILE_STREAM_SOURCES]; }

/* VRAM tile base of a streamed tile source */
uint16_t tile_stream_tile_base(unsigned source) { return tile_base[source % TILE_STREAM_SOURCES]; }

/* ROM 0x2216 level_task_node_recycle + the callers' field setup: queues a transfer that is not tied to a source (plane B tile data). */
void tile_stream_queue_upload(uint16_t dest, uint32_t src, uint32_t bytes) {
    Job j;
    j.source = 0xFFFF; j.dest = dest; j.src = src; j.bytes = (uint16_t)bytes;
    if (queue_len < QUEUE_MAX) queue[queue_len++] = j;
}

void tile_stream_init(uint32_t regions_rom, uint32_t sources_rom, uint32_t source_base, uint16_t vram) {   /* ROM 0x2060 */
    regions = regions_rom; sources = sources_rom; base_rom = source_base; vram_base = vram;
    for (region_count = 0; rom32(regions + region_count * REGION_SIZE) != 0x4361726Cu; region_count++) {}   /* 'Carl' */
    memset(cur, 0, sizeof cur); memset(prev, 0, sizeof prev);
    memset(dest_of, 0, sizeof dest_of); memset(tile_base, 0, sizeof tile_base); memset(palette_of, 0, sizeof palette_of);
    queue_len = 0;
}

/* ROM 0x2060 again with the same lists: forgets every streamed source */
void tile_stream_restart(void) { tile_stream_init(regions, sources, base_rom, vram_base); }

static void acquire(unsigned k) {                   /* ROM 0x2122 */
    uint32_t e = sources + k * SOURCE_SIZE;
    Job j; uint32_t size; uint16_t line;
    j.source = k; j.dest = dest_of[k]; j.src = rom32(e) + base_rom; j.bytes = rom16(e + 4);
    tile_base[k] = (uint16_t)(j.dest >> 5);
    size = j.bytes;
    if (size > VRAM_AREA || (int16_t)(j.dest - vram_base) < 0) { j.bytes = 2; j.dest = vram_base; }
    else {
        uint32_t end = size + (uint16_t)(j.dest - vram_base);
        if (end >= VRAM_AREA) j.bytes = (uint16_t)(j.bytes - (end - VRAM_AREA));
    }
    if (queue_len < QUEUE_MAX) queue[queue_len++] = j;
    palette_of[k] = rom32(e + 6);
    line = palette_set_acquire_direct(palette_of[k], 0);
    if ((line & 0xFF) == 0) tile_base[k] = (uint16_t)(tile_base[k] | line); else palette_of[k] = 0;
}

static void release(unsigned k) {                   /* ROM 0x2236 */
    unsigned i;
    if (palette_of[k]) palette_refcount_release_direct(palette_of[k], tile_base[k]);
    for (i = 0; i < queue_len; i++)
        if (queue[i].source == k) { memmove(&queue[i], &queue[i + 1], (queue_len - i - 1) * sizeof queue[0]); queue_len--; break; }
}

void tile_stream_update(int cx, int cy, int budget) {      /* ROM 0x22DA */
    unsigned i, k;
    cx >>= 3; cy >>= 3;
    memcpy(prev, cur, sizeof cur); memset(cur, 0, sizeof cur);
    for (i = 0; i < region_count; i++) {
        uint32_t r = regions + i * REGION_SIZE;
        unsigned id;
        if (cx < (int16_t)rom16(r) || cy < (int16_t)rom16(r + 2) || cx >= (int16_t)rom16(r + 4) || cy >= (int16_t)rom16(r + 6)) continue;
        id = rom16(r + 8) % TILE_STREAM_SOURCES;
        cur[id]++;
        dest_of[id] = (uint16_t)(rom16(r + 0xC) + vram_base);
    }
    for (k = 0; k < TILE_STREAM_SOURCES; k++) {
        if (prev[k]) { if (!cur[k]) release(k); }
        else if (cur[k]) acquire(k);
    }
    while (queue_len && budget > 0) {                  /* ROM 0x23D0: transfer as much as the budget allows */
        Job *j = &queue[0];
        int n = j->bytes;
        budget -= n;
        if (budget < 0) { n += budget; budget = 0; }
        j->bytes = (uint16_t)(j->bytes - n);
        if (n >= 2) dma_queue_add_bytes(DMA_VRAM, j->dest, g_rom + j->src, (uint16_t)(n >> 1));
        j->dest = (uint16_t)(j->dest + n); j->src += (uint32_t)n;
        if (j->bytes == 0) { memmove(&queue[0], &queue[1], (queue_len - 1) * sizeof queue[0]); queue_len--; }
    }
}
