/* The object system (ROM 0x751AC object_spawn_stub, 0x75204 object_spawn_to_list, 0x75234 object_alloc, 0x78E90 object_run_next,
 * 0x78E9E object_init_header, 0x78EC0 object_destroy_default ...).
 *
 * Model of the original: every game object is a 32-byte pool slot created from a ROM template. The template's type selects five
 * methods (update, init, destroy, suspend, resume) from the table at ROM 0x270FD6. Objects of one list are chained through
 * Object.next; the engine runs a list by calling each handler with (object, the list slot that points at it, the owner state).
 * Level content is created by executing a CHAIN of templates: each template spawns one object, which runs once, and the chain
 * continues with the template's link field. */
#ifndef OBJECT_H
#define OBJECT_H
#include <stdint.h>
#include "object/owner_state.h"
#include "object/object_data.h"

typedef struct Object Object;
/* A handler returns OBJECT_NEXT when the walk continues with the next object of the list (the original jumps to the next object) or
 * OBJECT_STOP when it ends the walk (plain rts, e.g. the suspend/resume methods of view_region_gate). link = the slot that points at self. */
typedef int (*ObjectFn)(Object *self, Object **link, OwnerState *owner);
enum { OBJECT_STOP = 0, OBJECT_NEXT = 1 };
typedef void (*ObjectInitFn)(Object *self, uint32_t template_rom, OwnerState *owner);

enum { OBJECT_TYPE_COUNT = 13 };

typedef struct ObjectType {
    ObjectFn     update, destroy, suspend, resume;
    ObjectInitFn init;
} ObjectType;

struct Object {
    ObjectFn handler;           /* current handler (original +2, behind a jmp opcode at +0) */
    uint16_t type;              /* object type index 0..12 (the original stores the byte offset index*20 at +6) */
    Object  *next;              /* next object of the chain (original +8); before the chain runs it holds the NEXT TEMPLATE address */
    uint32_t next_template;     /* ROM address of the next template while a template chain is being built (0 = end) */
    ObjectData data;            /* per-type fields (original +0xC..+0x1F) */
};

void object_system_init(void);                                    /* ROM 0x75038 (pool of 0x80 slots) */
void object_type_register(unsigned type, const ObjectType *methods);
Object *object_alloc(void);                                       /* ROM 0x75234 */
enum { OBJECT_SLOT_BYTES = 0x20 };                                /* pool slot size; terrain segments share the pool */
void   *object_alloc_slot(void);                                  /* raw slot for non-object users (terrain segments) */
void    object_free_slot(void *slot);
void    object_free(Object *o);                                   /* ROM 0x75248 */

/* ROM 0x75204 object_spawn_to_list: allocates an object for the template and pushes it at the head of *list_head; returns it (NULL for template 0). */
Object *object_spawn_to_list(uint32_t template_rom, Object **list_head, OwnerState *owner);
/* ROM 0x751AC object_spawn_stub: executes the template chain starting at template_rom, appending each new object at *link and running it once. */
void    object_spawn_chain(uint32_t template_rom, Object **link, OwnerState *owner);
/* Runs every object of the list (the engine's per-frame pass over a chain). */
void    object_run_list(Object **head, OwnerState *owner);

typedef enum { OBJECT_METHOD_UPDATE, OBJECT_METHOD_DESTROY, OBJECT_METHOD_SUSPEND, OBJECT_METHOD_RESUME } ObjectMethod;   /* init is called through the spawn functions */
ObjectFn object_method(unsigned type, ObjectMethod method);   /* the type table entry (ROM 0x270FD6 column) */
void object_chain_apply(Object **head, ObjectMethod method, OwnerState *owner);   /* ROM 0x75172 object_chain_init */

/* Base methods (type 0): ROM 0x78E9E, 0x78EC0, 0x78ED6, 0x78EF6. */
void object_init_header(Object *self, uint32_t template_rom);
int  object_destroy_default(Object *self, Object **link, OwnerState *owner);   /* unlinks, frees */
int  object_suspend_default(Object *self, Object **link, OwnerState *owner);
int  object_resume_default(Object *self, Object **link, OwnerState *owner);
#endif
