#include <stdio.h>
#include "collision/surface.h"
#include "object/object.h"
#include "game.h"

typedef char surface_fits_slot[sizeof(Surface) <= sizeof(Object) ? 1 : -1];

static DList lists[2];                                       /* RAM -0x571C (A), -0x5718 (B) */

/* ROM 0x764E4: empties the two surface lists */
void surface_lists_reset(void) { lists[0].head = 0; lists[1].head = 0; }

/* ROM 0x764F2: allocates a surface and its terrain segment and links it into a list */
Surface *surface_add(SurfaceList list) {
    Surface *s = object_alloc_slot();
    if (!s) hw_fatal("surface_add: pool exhausted");
    dlist_push_front(&lists[list], &s->node);
    s->segment = terrain_segment_alloc();
    return s;
}

/* ROM 0x76516: unlinks and frees a surface, its terrain segment is marked dead */
void surface_remove(SurfaceList list, Surface *s) {
    s->segment->dead = 1; s->segment->parity = gs.engine_ticks;
    dlist_remove(&lists[list], &s->node);
    object_free_slot(s);
}

/* ROM 0x76536: takes a surface out of its list */
void surface_unlink(SurfaceList list, Surface *s) { dlist_remove(&lists[list], &s->node); }
/* ROM 0x76542: puts a surface at the head of its list */
void surface_link(SurfaceList list, Surface *s) { dlist_push_front(&lists[list], &s->node); }
Surface *surface_first(SurfaceList list) { return (Surface *)lists[list].head; }
/* C only: diagnostic counter */
unsigned surface_count(SurfaceList list) { unsigned n = 0; const DListNode *p; for (p = lists[list].head; p; p = p->next) n++; return n; }

#define SURFACE_CALLBACKS_MAX 16
static struct { uint32_t addr; SurfaceCallback fn; } surface_callbacks[SURFACE_CALLBACKS_MAX];
static unsigned surface_callback_count;

/* C only: registers the C port of a surface landing callback */
void surface_callback_register(uint32_t rom_addr, SurfaceCallback fn) {
    if (surface_callback_count < SURFACE_CALLBACKS_MAX) { surface_callbacks[surface_callback_count].addr = rom_addr & 0xFFFFFF; surface_callbacks[surface_callback_count].fn = fn; surface_callback_count++; }
}

/* runs the surface's landing callback */
void surface_callback_run(Surface *surface, struct OwnerState *actor) {
    static uint32_t last_missing; unsigned i; uint32_t addr = surface->param & 0xFFFFFF;
    if (!addr) return;
    for (i = 0; i < surface_callback_count; i++) if (surface_callbacks[i].addr == addr) { surface_callbacks[i].fn(surface, actor); return; }
    if (addr != last_missing) { last_missing = addr; fprintf(stderr, "surface callback 0x%06X is not ported\n", (unsigned)addr); }
}
