/* Terrain segments: moving reference frames (platforms, rafts, scrolling ground) that actors stand on (ROM 0x75298 terrain_segment_alloc,
 * 0x752BA terrain_segment_collect). A segment is a pool slot with an origin and a use count; actors standing on it hold a use.
 * Segments are created by the moving-surface object types and reclaimed here once flagged dead and unused. */
#ifndef TERRAIN_SEGMENT_H
#define TERRAIN_SEGMENT_H
#include <stdint.h>

typedef struct TerrainSegment TerrainSegment;
struct TerrainSegment {
    int16_t         x, y;           /* +0, +2: origin in world pixels */
    uint8_t         flag;           /* +4 */
    uint8_t         parity;         /* +5: engine tick of the last collect pass that kept it */
    TerrainSegment *next;           /* +6: list link */
    uint8_t         dead;           /* +0xA: owner released it */
    uint8_t         users;          /* +0xB: actors currently standing on it */
};

void            terrain_segments_reset(void);
TerrainSegment *terrain_segment_alloc(void);       /* ROM 0x75298: new segment at the head of the list */
void            terrain_segments_collect(void);    /* ROM 0x752BA: frees dead segments nobody stands on */
unsigned        terrain_segment_count(void);
#endif
