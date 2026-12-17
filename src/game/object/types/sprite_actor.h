/* Object type 7 objtype_sprite_actor (ROM 0x75C2C update, 0x75EE2 off-screen handler, 0x76008 init, 0x760A0 destroy):
 * an animated sprite placed relative to the actor origin. VRAM and palette are only held while the actor is inside the visibility box of its
 * animation; outside it only the animation clock keeps running. Template: +0xC animation, +0x10 duration bias, +0x11 hold flag, +0x12 event bit. */
#ifndef SPRITE_ACTOR_H
#define SPRITE_ACTOR_H
#include "object/object.h"

extern const ObjectType objtype_sprite_actor;
/* Object type 8 objtype_streamed_sprite_actor (ROM 0x78112 update, 0x78376 off-screen handler, 0x78478 init, 0x784FC destroy): the same animated
 * sprite for frames whose tiles live in decompressed RAM blocks (see anim_tile_range_register). Differences from type 7: no owner frame mirror,
 * no actor position offset, no debug colours, first update always loads frame 0. */
extern const ObjectType objtype_streamed_sprite_actor;

int objtype_sprite_actor_update(Object *self, Object **link, OwnerState *owner);
int objtype_sprite_actor_offscreen_handler(Object *self, Object **link, OwnerState *owner);
void objtype_sprite_actor_init(Object *self, uint32_t template_rom, OwnerState *owner);
int  objtype_streamed_sprite_actor_update(Object *self, Object **link, OwnerState *owner);
int  objtype_streamed_sprite_actor_offscreen_handler(Object *self, Object **link, OwnerState *owner);
void objtype_streamed_sprite_actor_init(Object *self, uint32_t template_rom, OwnerState *owner);
int objtype_sprite_actor_destroy(Object *self, Object **link, OwnerState *owner);
#endif
