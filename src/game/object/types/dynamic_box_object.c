#include "object/types/dynamic_box_object.h"
#include "collision/dynamic_box.h"
#include "game.h"

/* ROM 0x77FBC */
static int box_update(Object *self, Object **link, OwnerState *owner) {
    DynamicBoxData *b = &self->data.dynamic_box; (void)link; (void)owner;
    b->x = gs.actor_origin_x; b->y = gs.actor_origin_y;
    return OBJECT_NEXT;
}
/* ROM 0x77FD6 */
static void box_init(Object *self, uint32_t tpl, OwnerState *owner) {
    DynamicBoxData *b = &self->data.dynamic_box; unsigned i; (void)owner;
    b->x = gs.actor_origin_x; b->y = gs.actor_origin_y;
    dynamic_box_add(&b->node);
    for (i = 0; i < 6; i++) b->box[i] = rom16(tpl + 0xC + i * 2);
    object_init_header(self, tpl);
}
/* ROM 0x7800C */
static int box_destroy(Object *self, Object **link, OwnerState *owner) {
    dynamic_box_remove(&self->data.dynamic_box.node);
    return object_destroy_default(self, link, owner);
}

const ObjectType objtype_dynamic_box_object = { box_update, box_destroy, object_suspend_default, object_resume_default, box_init };
