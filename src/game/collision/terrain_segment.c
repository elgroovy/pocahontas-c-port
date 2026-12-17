#include "collision/terrain_segment.h"
#include "object/object.h"
#include "game.h"

typedef char segment_fits_slot[sizeof(TerrainSegment) <= sizeof(Object) ? 1 : -1];

static TerrainSegment *head;                       /* RAM -0x6866 terrain_segment_list */

/* empties the terrain segment list */
void terrain_segments_reset(void) { head = 0; }

/* ROM 0x75298: new segment at the head of the list */
TerrainSegment *terrain_segment_alloc(void) {
    TerrainSegment *s = object_alloc_slot();
    if (!s) hw_fatal("terrain_segment_alloc: pool exhausted");
    s->next = head; head = s;
    s->users = 0; s->dead = 0; s->flag = 0; s->parity = gs.engine_ticks;
    return s;
}

/* ROM 0x752BA: frees dead segments nobody stands on */
void terrain_segments_collect(void) {
    TerrainSegment **link = &head;
    while (*link) {
        TerrainSegment *s = *link;
        if (s->dead) {
            s->parity = gs.engine_ticks;
            if (!s->users) { *link = s->next; object_free_slot(s); continue; }
        }
        link = &s->next;
    }
}

/* C only: diagnostic counter */
unsigned terrain_segment_count(void) { unsigned n = 0; const TerrainSegment *s; for (s = head; s; s = s->next) n++; return n; }
