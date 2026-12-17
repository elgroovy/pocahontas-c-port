/* Object types 1 objtype_spawn_group (ROM 0x7756E update, 0x777BE cull handler, 0x7787E init, 0x77970 destroy) and
 * 2 objtype_spawn_group_child (0x7878C update, 0x787E0 init, 0x7882C destroy, 0x7886C suspend, 0x78886 resume).
 *
 * A spawn_group is an actor: it allocates an actor state block, joins a collision group and runs
 *   controller code (inline in the child template at +0x18), a state script, and two sub-object lists.
 * Actor definition (template +0xC): +0 group number, +2 child template, +6/+7 land_event/wall_event, +8 hit event bit, +0xA target groups,
 * +0xC hit response script. Group template: +0xC definition, +0x10/+0x12 start x/y, +0x14 base attribute, +0x16 layer.
 * Child template: +0xC state script, +0x10 init script, +0x14 template spawned into list_b, +0x18 inline controller code.
 * A group far outside the camera window leaves its collision group and idles in objtype_spawn_group_cull_handler until it is near again. */
#ifndef SPAWN_GROUP_H
#define SPAWN_GROUP_H
#include "object/object.h"

extern const ObjectType objtype_spawn_group;
extern const ObjectType objtype_spawn_group_child;

int objtype_spawn_group_update(Object *self, Object **link, OwnerState *owner);
int objtype_spawn_group_cull_handler(Object *self, Object **link, OwnerState *owner);

/* ROM 0x786EE object_spawn_template_with_children: the container switches to another state template: its sub-objects are destroyed, the new init
 * script runs, then the state script, controller and the template's own sub-object (run once) replace the old ones. */
void container_enter_template(Object *self, uint32_t template_rom, OwnerState *owner);
/* ROM 0x7876E object_spawn_template_child: drops the state script and spawns the template as sub-object (run once) next to the existing ones. */
void container_spawn_template(Object *self, uint32_t template_rom, OwnerState *owner);
/* Spawns a template into the container's first sub-object list (what the init scripts do with `lea $14(a0),a4; object_spawn_to_list`). */
Object *container_spawn_in_list_a(Object *self, uint32_t template_rom, OwnerState *owner);
/* The object the last container_spawn_in_list_a created (the 68000 code finds it in a2 after the spawn call). */
Object *container_last_spawned(void);
/* The state template whose init script is running (the original passes it in a2). */
uint32_t container_init_template(void);
#endif
