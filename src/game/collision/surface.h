/* Collision surfaces (ROM 0x764E4 surface_lists_reset, 0x764F2 surface_add, 0x76516 surface_remove, 0x76536 unlink, 0x76542 link; the
 * second list for the "b" variant at -0x5718 uses 0x79182 / 0x791A8). A surface is a solid or platform region that follows a terrain
 * segment; moving_surface objects own them. surface_query (0x7654E) walks both lists; it is ported with the player's collision code. */
#ifndef SURFACE_H
#define SURFACE_H
#include <stdint.h>
#include "core/dlist.h"
#include "collision/terrain_segment.h"

struct OwnerState;

typedef struct Surface {
    DListNode        node;          /* +0 / +2: list links (newest first) */
    uint32_t         shape;         /* +4: ROM address of the detailed shape (box list); 0 for plain boxes */
    uint16_t         mask;          /* collision mask: type 3 = flag bytes template +0x1C/+0x1D, type 10 = template word +0xC */
    TerrainSegment  *segment;       /* +8: the moving reference frame the box follows */
    int16_t          ext_x_pos;     /* +0xC: extents of the box around the segment origin */
    int16_t          ext_y_pos;     /* +0xE */
    int16_t          ext_x_neg;     /* +0x10 */
    int16_t          ext_y_neg;     /* +0x12 */
    int16_t          dy;            /* +0x14: vertical movement of the segment during the last update */
    uint32_t         param;         /* +0x16: type specific long copied from the template */
    struct OwnerState *owner;       /* +0x1A: the actor the surface belongs to */
} Surface;

typedef enum { SURFACE_LIST_A, SURFACE_LIST_B } SurfaceList;

void     surface_lists_reset(void);
Surface *surface_add(SurfaceList list);                     /* new surface + terrain segment, linked at the list head */
void     surface_remove(SurfaceList list, Surface *s);      /* marks the segment dead, unlinks and frees */
void     surface_unlink(SurfaceList list, Surface *s);      /* suspend */
void     surface_link(SurfaceList list, Surface *s);        /* resume */
Surface *surface_first(SurfaceList list);

/* The parameter long of a surface (+0x16) is the ROM address of a routine run when an actor attaches to the surface (ROM 0x78FB6 calls it
 * with a1 = the actor, d2 = the surface). Routines are C functions registered under that ROM address; an unregistered one is reported once. */
typedef void (*SurfaceCallback)(Surface *surface, struct OwnerState *actor);
void surface_callback_register(uint32_t rom_addr, SurfaceCallback fn);
void surface_callback_run(Surface *surface, struct OwnerState *actor);
unsigned surface_count(SurfaceList list);
#endif
