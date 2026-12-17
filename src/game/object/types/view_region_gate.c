#include "object/types/view_region_gate.h"
#include "game.h"

/* ROM 0x77EF0 */
static int gate_update(Object *self, Object **link, OwnerState *owner) {
    ViewRegionGateData *g = &self->data.view_gate; uint16_t saved; (void)link;
    int inside = gs.camera_x < g->x_max && gs.camera_x > g->x_min && gs.camera_y < g->y_max && gs.camera_y > g->y_min;
    if (inside) g->pending = 0;
    else {
        gs.view_gate_outside = 1;
        if (!g->drew && !g->pending) { gs.view_gate_outside = 0; return OBJECT_NEXT; }
        g->pending = 0;
    }
    saved = gs.actors_drawn; gs.actors_drawn = 0;
    object_run_list(&g->children, owner);
    g->drew = (uint8_t)gs.actors_drawn;                       /* the original keeps the low byte of the count */
    gs.actors_drawn = (uint16_t)(saved + 1);
    gs.view_gate_outside = 0;
    return OBJECT_NEXT;
}

/* ROM 0x77F72: copies the rectangle (8 bytes at template +0xC) */
static void gate_init(Object *self, uint32_t tpl, OwnerState *owner) {
    ViewRegionGateData *g = &self->data.view_gate; (void)owner;
    object_init_header(self, tpl);
    g->x_max = (int16_t)rom16(tpl + 0xC); g->y_max = (int16_t)rom16(tpl + 0xE); g->x_min = (int16_t)rom16(tpl + 0x10); g->y_min = (int16_t)rom16(tpl + 0x12);
    g->children = 0; g->drew = 0; g->pending = 0xFF;
}

static int gate_stop(Object *self, Object **link, OwnerState *owner) { (void)self; (void)link; (void)owner; return OBJECT_STOP; }   /* ROM 0x77F90, 0x77F92: rts */

const ObjectType objtype_view_region_gate = { gate_update, object_destroy_default, gate_stop, gate_stop, gate_init };
