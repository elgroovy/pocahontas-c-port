#include <stdio.h>
#include "object.h"
#include "core/pool.h"
#include "game.h"

static Pool        object_pool;
static ObjectType  type_table[OBJECT_TYPE_COUNT];
static int         type_ported[OBJECT_TYPE_COUNT];
enum { OBJECT_POOL_SLOTS = 0x80 };

/* ROM 0x75038 world_init (object part) */
void object_system_init(void) { pool_destroy(&object_pool); pool_init(&object_pool, OBJECT_POOL_SLOTS, sizeof(Object)); }

/* C only: registers a type's method table (the ROM table is at 0x270FD6) */
void object_type_register(unsigned type, const ObjectType *methods) {
    if (type >= OBJECT_TYPE_COUNT) hw_fatal("object_type_register: bad type");
    type_table[type] = *methods; type_ported[type] = 1;
}

Object *object_alloc(void) { return pool_alloc(&object_pool); }               /* ROM 0x75234 */
/* ROM 0x75234: raw pool slot for users that are not objects */
void   *object_alloc_slot(void) { return pool_alloc(&object_pool); }
/* ROM 0x75248: returns a raw pool slot */
void    object_free_slot(void *slot) { pool_free(&object_pool, slot); }
void    object_free(Object *o) { pool_free(&object_pool, o); }               /* ROM 0x75248 */

/* Reads the template header: type word at +6 holds the type table byte offset (index * 20), link to the next template at +8. */
/* method table of the template's type */
static const ObjectType *type_of_template(uint32_t template_rom, unsigned *index) {
    unsigned i = rom16(template_rom + 6) / 20u;
    if (i >= OBJECT_TYPE_COUNT || !type_ported[i]) { fprintf(stderr, "template 0x%06X has type index %u\n", (unsigned)template_rom, i); hw_fatal("object type not ported"); }
    *index = i; return &type_table[i];
}

/* ROM 0x78E9E object_init_header: the original rebuilds the slot's jmp stub, handler, type and link; here: handler = update, type, next template. */
void object_init_header(Object *self, uint32_t template_rom) {
    unsigned i = rom16(template_rom + 6) / 20u;
    self->handler = type_table[i].update; self->type = (uint16_t)i; self->next_template = rom32(template_rom + 8);
}

/* ROM 0x75204 object_spawn_to_list */
Object *object_spawn_to_list(uint32_t template_rom, Object **list_head, OwnerState *owner) {
    unsigned i; const ObjectType *t; Object *o, *old_head;
    if (!template_rom) return 0;
    t = type_of_template(template_rom, &i);
    o = object_alloc(); if (!o) hw_fatal("object pool exhausted");
    old_head = *list_head; *list_head = o;
    t->init(o, template_rom, owner);
    o->next = old_head;
    return o;
}

/* ROM 0x751AC object_spawn_stub: spawn, link into the slot, run the new object once (jmp (a0)); its handler then continues the chain
 * through the template link (object_run_next). A handler that destroys itself leaves the slot at its successor, so appending continues there. */
void object_spawn_chain(uint32_t template_rom, Object **link, OwnerState *owner) {
    while (template_rom) {
        unsigned i; const ObjectType *t = type_of_template(template_rom, &i);
        Object *o = object_alloc(); if (!o) hw_fatal("object pool exhausted");
        *link = o;
        t->init(o, template_rom, owner);
        template_rom = o->next_template; o->next = 0;
        if (!o->handler(o, link, owner)) return;
        if (*link == o) link = &o->next;
    }
}

/* Per-frame pass: object_run_next jumps to each object in turn; a handler that destroys itself leaves *link at its successor. */
/* ROM 0x78E90: runs every object of a list */
void object_run_list(Object **head, OwnerState *owner) {
    Object **link = head;
    while (*link) {
        Object *o = *link;
        if (!o->handler(o, link, owner)) return;
        if (*link == o) link = &o->next;
    }
}

/* ROM 0x78EC0 object_destroy_default: unlink (*link = next), free. */
int object_destroy_default(Object *self, Object **link, OwnerState *owner) {
    (void)owner; *link = self->next; object_free(self); return OBJECT_NEXT;
}
/* ROM 0x78ED6 object_suspend_default: the next pass runs the type's 'resume' method (the object skips this pass). */
int object_suspend_default(Object *self, Object **link, OwnerState *owner) { (void)link; (void)owner; self->handler = type_table[self->type].resume; return OBJECT_NEXT; }
/* ROM 0x78EF6 object_resume_default: restores the type's update handler and runs it at once. */
int object_resume_default(Object *self, Object **link, OwnerState *owner) { self->handler = type_table[self->type].update; return self->handler(self, link, owner); }

/* entry of the type method table */
ObjectFn object_method(unsigned type, ObjectMethod m) {
    const ObjectType *t = &type_table[type];
    return m == OBJECT_METHOD_UPDATE ? t->update : m == OBJECT_METHOD_DESTROY ? t->destroy : m == OBJECT_METHOD_SUSPEND ? t->suspend : t->resume;
}

/* ROM 0x75172 object_chain_init: installs the given type-table method as the handler of every object of the chain, then runs the chain. */
void object_chain_apply(Object **head, ObjectMethod method, OwnerState *owner) {
    Object *o;
    for (o = *head; o; o = o->next) {
        o->handler = object_method(o->type, method);
    }
    object_run_list(head, owner);
}
