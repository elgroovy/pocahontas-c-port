#include "object/types/moving_surface.h"
#include "collision/surface.h"
#include "game.h"

/* ROM 0x78512 / 0x791CA */
static int surface_update(Object *self, Object **link, OwnerState *owner) {
    Surface *s = self->data.surface.surface; TerrainSegment *seg = s->segment; int16_t old_y = seg->y; (void)link; (void)owner;
    seg->x = gs.actor_origin_x; seg->y = gs.actor_origin_y; seg->parity = gs.engine_ticks;
    s->dy = (int16_t)(old_y - seg->y);
    return OBJECT_NEXT;
}

/* places its terrain segment at the actor */
static void place_segment(Surface *s, OwnerState *owner) {
    s->owner = owner; s->dy = 0;
    s->segment->x = gs.actor_origin_x; s->segment->y = gs.actor_origin_y;
}

/* ROM 0x78544 */
static void surface_init(Object *self, uint32_t tpl, OwnerState *owner) {
    Surface *s = surface_add(SURFACE_LIST_A);
    self->data.surface.surface = s;
    s->shape = rom32(tpl + 0xC) & 0xFFFFFF;
    s->ext_x_pos = (int16_t)rom16(tpl + 0x10); s->ext_y_pos = (int16_t)rom16(tpl + 0x12);
    s->ext_x_neg = (int16_t)rom16(tpl + 0x14); s->ext_y_neg = (int16_t)rom16(tpl + 0x16);
    s->param = rom32(tpl + 0x18);
    s->mask = (uint16_t)((rom8(tpl + 0x1C) << 8) | rom8(tpl + 0x1D));
    place_segment(s, owner);
    object_init_header(self, tpl);
}

/* ROM 0x79182 + 0x791FC */
static void surface_b_init(Object *self, uint32_t tpl, OwnerState *owner) {
    Surface *s = surface_add(SURFACE_LIST_B);
    self->data.surface.surface = s;
    s->mask = rom16(tpl + 0xC);
    s->ext_x_pos = (int16_t)rom16(tpl + 0xE); s->ext_y_pos = (int16_t)rom16(tpl + 0x10); s->ext_x_neg = (int16_t)rom16(tpl + 0x12);
    s->param = rom32(tpl + 0x14);
    place_segment(s, owner);
    object_init_header(self, tpl);
}

/* ROM 0x785B0 / 0x79254 */
static int surface_destroy(Object *self, Object **link, OwnerState *owner) {
    surface_remove(SURFACE_LIST_A, self->data.surface.surface);
    return object_destroy_default(self, link, owner);
}
/* ROM 0x79254: destroy of a list b surface object */
static int surface_b_destroy(Object *self, Object **link, OwnerState *owner) {
    surface_remove(SURFACE_LIST_B, self->data.surface.surface);
    return object_destroy_default(self, link, owner);
}
/* ROM 0x785D2 / 0x785EA: a suspended surface is invisible to collision queries */
static int surface_suspend(Object *self, Object **link, OwnerState *owner) {
    surface_unlink(SURFACE_LIST_A, self->data.surface.surface);
    return object_suspend_default(self, link, owner);
}
/* ROM 0x785EA: resume: the surface is linked into its list again */
static int surface_resume(Object *self, Object **link, OwnerState *owner) {
    surface_link(SURFACE_LIST_A, self->data.surface.surface);
    return object_resume_default(self, link, owner);
}

const ObjectType objtype_moving_surface = { surface_update, surface_destroy, surface_suspend, surface_resume, surface_init };
const ObjectType objtype_moving_surface_b = { surface_update, surface_b_destroy, object_suspend_default, object_resume_default, surface_b_init };
