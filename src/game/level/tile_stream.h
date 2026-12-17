/* Level tile streamer (ROM 0x2060 init, 0x22DA update, 0x2122 acquire, 0x2236 release, 0x23D0 transfer loop).
 * A level background's tile data is cut into up to 0x54 sources. A region table says which sources are needed while the camera centre is inside a
 * rectangle (in 8 pixel units); sources that come into view are queued for transfer to a fixed VRAM position and a palette set is acquired for them,
 * sources that leave the view release their palette and are dropped from the queue. The transfer spends a per frame byte budget. */
#ifndef TILE_STREAM_H
#define TILE_STREAM_H
#include <stdint.h>

enum { TILE_STREAM_SOURCES = 0x54 };

/* regions_rom: 14 byte entries {x0,y0,x1,y1, source id, ?, vram offset} ended by the marker 'Carl'; sources_rom: 10 byte entries {u32 offset, u16 bytes, u32 palette set};
 * source_base: ROM address the offsets are relative to; vram_base: VRAM byte address of the level tile area (plane A tag). */
void tile_stream_init(uint32_t regions_rom, uint32_t sources_rom, uint32_t source_base, uint16_t vram_base);
void tile_stream_restart(void);
void tile_stream_update(int centre_x, int centre_y, int budget_bytes);
/* non-zero while the camera is in a region that needs the source (RAM -0x7C62 + source) */
int      tile_stream_in_view(unsigned source);
uint16_t tile_stream_dest(unsigned source);    /* VRAM byte address the source is streamed to (RAM -0x78A2) */
/* Tile number (VRAM address >> 5) | palette line code of a source, as added to the tile words by the plane fillers (RAM -0x76A2). */
uint16_t tile_stream_tile_base(unsigned source);
/* ROM 0x2216 level_task_node_recycle + the callers' field setup: queues a transfer that is not tied to a source (plane B tile data). */
void tile_stream_queue_upload(uint16_t vram_dest, uint32_t rom_src, uint32_t bytes);
#endif
