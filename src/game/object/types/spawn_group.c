#include <stdlib.h>
#include <stdio.h>
#include "object/types/spawn_group.h"
#include "object/actor_group.h"
#include "object/script.h"
#include "core/heap.h"
#include "gfx/sprite.h"
#include "game.h"
#include <string.h>

enum {
    DEF_GROUP = 0, DEF_CHILD = 2, DEF_ATTR_21 = 6, DEF_ATTR_32 = 7, DEF_HIT_EVENT = 8, DEF_TARGETS = 0xA, DEF_HIT_RESPONSE = 0xC,
    TPL_DEF = 0xC, TPL_X = 0x10, TPL_Y = 0x12, TPL_ATTR = 0x14, TPL_LAYER = 0x16,
    CHILD_SCRIPT = 0xC, CHILD_INIT = 0x10, CHILD_SPAWN = 0x14, CHILD_CODE = 0x18,
    DEBUG_COLOUR_COLLIDE = 0x00F0, DEBUG_COLOUR_SCRIPT = 0x000F, DEBUG_COLOUR_LISTS = 0x0880, DEBUG_COLOUR_CULLED = 0x0000
};

static uint32_t init_template;                    /* a2 of the init script being run: the template just entered */
/* the template whose init script is running */
uint32_t container_init_template(void) { return init_template; }

/* Active window around the camera in screen pixels (ROM 0x77682..0x776AA). */
typedef struct Window { int16_t x0, x1, y0, y1; } Window;
/* the camera window for the actor's cull flags */
static Window window_of(uint8_t cull_flags) {
    Window w = { -0x40, 0x180, 0, 0x120 };
    if (cull_flags & OWNER_CULL_WIDE) { w.x0 = -0x100; w.x1 = 0x240; }
    if (cull_flags & OWNER_CULL_TALL) { w.y0 = -0xC0; w.y1 = 0x1E0; }
    return w;
}
/* actor x in the world (anchor + position) */
static int16_t actor_world_x(const OwnerState *a) { return (int16_t)(a->anchor->x + (int16_t)(a->x >> 16)); }
/* actor y in the world */
static int16_t actor_world_y(const OwnerState *a) { return (int16_t)(a->anchor->y + (int16_t)(a->y >> 16)); }

/* The original keeps a4 across these calls; sub-lists are walked with the actor state of the group. */
/* runs a sub-object list when it is not empty */
static void run_list(Object **head, OwnerState *owner) { if (*head) object_run_list(head, owner); }

/* Shared by both container types: controller, state script, list_a, list_b (ROM 0x7878C). */
static void run_container(Object *self, Object **link, OwnerState *owner) {
    ContainerData *c = &self->data.container;
    script_run(c->ctrl, self, link, owner);
    script_run(c->script, self, link, owner);
    run_list(&c->list_a, owner);
    run_list(&c->list_b, owner);
}

/* ROM 0x7756E */
int objtype_spawn_group_update(Object *self, Object **link, OwnerState *world_owner) {
    ContainerData *c = &self->data.container; OwnerState *me = c->actor; uint16_t saved_drawn; int cull = 0; (void)world_owner;
    gs.group_kill_request = 0;
    gs.actor_origin_x = actor_world_x(me); gs.actor_origin_y = actor_world_y(me);
    actor_groups_collide(me);
    gfx_debug_flash(DEBUG_COLOUR_COLLIDE);
    saved_drawn = gs.actors_drawn; gs.actors_drawn = 0;
    script_run(c->ctrl, self, link, me);
    script_run(c->script, self, link, me);
    gfx_debug_flash(DEBUG_COLOUR_SCRIPT);
    run_list(&c->list_a, me);
    gfx_debug_flash(DEBUG_COLOUR_LISTS);
    run_list(&c->list_b, me);
    if (gs.view_gate_outside) cull = 1;
    else if (!(me->cull_flags & OWNER_CULL_NEVER) && gs.actors_drawn == 0) {       /* nothing of it was drawn: is it near the camera? */
        Window w = window_of(me->cull_flags);
        int16_t x = (int16_t)(gs.actor_origin_x - gs.camera_x), y = (int16_t)(gs.actor_origin_y - gs.camera_y);
        cull = !(x > w.x0 && x < w.x1 && y > w.y0 && y <= w.y1);                   /* y uses <= here but < in the cull handler (ROM) */
    }
    if (cull) { actor_group_remove(me); self->handler = objtype_spawn_group_cull_handler; }
    else gs.actors_drawn++;
    gs.actors_drawn = (uint16_t)(gs.actors_drawn + saved_drawn);
    if (gs.group_kill_request) self->handler = object_method(self->type, OBJECT_METHOD_DESTROY);
    return OBJECT_NEXT;
}

/* ROM 0x777BE: the group is out of the active window; it comes back when the actor's position is inside it again. */
int objtype_spawn_group_cull_handler(Object *self, Object **link, OwnerState *world_owner) {
    OwnerState *me = self->data.container.actor; (void)link; (void)world_owner;
    gfx_debug_flash(DEBUG_COLOUR_CULLED);
    if (!gs.view_gate_outside) {
        int near_camera = 1;
        if (!(me->cull_flags & OWNER_CULL_NEVER)) {
            Window w = window_of(me->cull_flags);
            int16_t x = (int16_t)(actor_world_x(me) - gs.camera_x), y = (int16_t)(actor_world_y(me) - gs.camera_y);
            near_camera = x > w.x0 && x < w.x1 && y > w.y0 && y < w.y1;
        }
        if (near_camera) { self->handler = objtype_spawn_group_update; actor_group_insert(me); }
    }
    return OBJECT_NEXT;
}

/* ROM 0x787E0 child init; the group init (0x7787E) runs it on the group object with the child template of the actor definition. */
static void container_init(Object *self, uint32_t child_tpl, OwnerState *owner) {
    ContainerData *c = &self->data.container; uint32_t spawn;
    object_init_header(self, child_tpl);
    c->script = rom32(child_tpl + CHILD_SCRIPT) & 0xFFFFFF;
    c->list_a = 0; c->list_b = 0;
    c->ctrl = child_tpl + CHILD_CODE;
    init_template = child_tpl;
    script_run(rom32(child_tpl + CHILD_INIT), self, 0, owner);
    spawn = rom32(child_tpl + CHILD_SPAWN) & 0xFFFFFF;
    if (spawn) object_spawn_to_list(spawn, &c->list_b, owner);
}

/* ROM 0x787E0: init of a spawn group child (type 2) */
static void child_init(Object *self, uint32_t tpl, OwnerState *owner) { container_init(self, tpl, owner); }

/* ROM 0x7787E */
static void group_init(Object *self, uint32_t tpl, OwnerState *world_owner) {
    ContainerData *c = &self->data.container; OwnerState *a; uint32_t def = rom32(tpl + TPL_DEF) & 0xFFFFFF; (void)world_owner;
    gs.group_count++;
    a = heap_alloc(sizeof *a); if (!a) hw_fatal("spawn_group: out of memory");
    c->actor = a;
    a->base_attr = rom16(tpl + TPL_ATTR); a->layer = rom16(tpl + TPL_LAYER);
    a->target_groups = rom16(def + DEF_TARGETS);
    a->group_bit = (uint16_t)(1u << (rom16(def + DEF_GROUP) & 15));
    actor_group_insert(a);
    a->anchor = &gs.camera_anchor;
    a->land_event = rom8(def + DEF_ATTR_21); a->wall_event = rom8(def + DEF_ATTR_32);
    a->x = (int32_t)((uint32_t)rom16(tpl + TPL_X) << 16); a->y = (int32_t)((uint32_t)rom16(tpl + TPL_Y) << 16);
    a->hit_response = rom32(def + DEF_HIT_RESPONSE) & 0xFFFFFF;
    a->hitbox_last = -1; a->hurtbox_last = -1;
    a->hit_event = rom8(def + DEF_HIT_EVENT);
    container_init(self, rom32(def + DEF_CHILD) & 0xFFFFFF, a);
    object_init_header(self, tpl);
}

/* Walks a destroy through a sub-list: every object's destroy method runs (chain_init) */
/* destroys the first sub-object list */
static void destroy_list_a(Object *self, OwnerState *owner) { if (self->data.container.list_a) object_chain_apply(&self->data.container.list_a, OBJECT_METHOD_DESTROY, owner); }
/* list_b: only its head gets the destroy method, the walk then continues with the others' current handlers (ROM 0x779A2..0x779BE) */
static void destroy_list_b(Object *self, OwnerState *owner) {
    Object **head = &self->data.container.list_b;
    if (!*head) return;
    (*head)->handler = object_method((*head)->type, OBJECT_METHOD_DESTROY);
    object_run_list(head, owner);
}

/* ROM 0x786EE */
void container_enter_template(Object *self, uint32_t tpl, OwnerState *owner) {
    ContainerData *c = &self->data.container; uint32_t init = rom32(tpl + CHILD_INIT) & 0xFFFFFF, spawn = rom32(tpl + CHILD_SPAWN) & 0xFFFFFF;
    destroy_list_a(self, owner); destroy_list_b(self, owner);
    c->list_a = 0;
    c->ctrl = tpl + CHILD_CODE;
    init_template = tpl;
    script_run(init, self, 0, owner);
    c->script = rom32(tpl + CHILD_SCRIPT) & 0xFFFFFF;
    c->list_b = 0;
    if (spawn) { Object *o = object_spawn_to_list(spawn, &c->list_b, owner); if (o) o->handler(o, &c->list_b, owner); }
}

/* ROM 0x7876E */
void container_spawn_template(Object *self, uint32_t tpl, OwnerState *owner) {
    ContainerData *c = &self->data.container; Object *o;
    c->script = 0; c->list_b = 0;
    o = object_spawn_to_list(tpl, &c->list_b, owner);
    if (o) o->handler(o, &c->list_b, owner);
}

static Object *last_spawned;                      /* a2 after the last object_spawn_to_list made by an init script */
/* the object just created */
Object *container_last_spawned(void) { return last_spawned; }
/* what the init scripts do: object_spawn_to_list into the container's first list (+0x14) */
Object *container_spawn_in_list_a(Object *self, uint32_t tpl, OwnerState *owner) { return last_spawned = object_spawn_to_list(tpl, &self->data.container.list_a, owner); }

/* ROM 0x77970 */
static int group_destroy(Object *self, Object **link, OwnerState *owner) {
    OwnerState *me = self->data.container.actor;
    gs.group_count--;
    actor_group_remove(me);
    destroy_list_a(self, me); destroy_list_b(self, me);
    heap_free(me);
    return object_destroy_default(self, link, owner);
}

/* ROM 0x7882C */
static int child_destroy(Object *self, Object **link, OwnerState *owner) {
    destroy_list_a(self, owner); destroy_list_b(self, owner);
    return object_destroy_default(self, link, owner);
}
/* ROM 0x7886C, 0x78886: the method is applied to the objects of list_a, then to the object itself */
static int child_suspend(Object *self, Object **link, OwnerState *owner) {
    if (self->data.container.list_a) object_chain_apply(&self->data.container.list_a, OBJECT_METHOD_SUSPEND, owner);
    return object_suspend_default(self, link, owner);
}
/* ROM 0x78886: resume of a spawn group child: resumes its sub-objects, then itself */
static int child_resume(Object *self, Object **link, OwnerState *owner) {
    if (self->data.container.list_a) object_chain_apply(&self->data.container.list_a, OBJECT_METHOD_RESUME, owner);
    return object_resume_default(self, link, owner);
}
/* ROM 0x7878C: update of a spawn group child: controller, state script, sub-objects */
static int child_update(Object *self, Object **link, OwnerState *owner) { run_container(self, link, owner); return OBJECT_NEXT; }

const ObjectType objtype_spawn_group = { objtype_spawn_group_update, group_destroy, child_suspend, child_resume, group_init };
const ObjectType objtype_spawn_group_child = { child_update, child_destroy, child_suspend, child_resume, child_init };
