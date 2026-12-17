/* The water scenery of level 1 (ROM 0x45680..0x45B40): lily pads and the splashes they make. The templates (group definition child 0x45680) are decoded
 * into player/player_states_data.c; this file ports the parts of their init scripts that the decoder leaves as a tail: the sprites spawned after the
 * first operations and the small adjustments of the sprites just spawned (ROM keeps the new object in a2). */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "collision/surface.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    ROM_PAD_INIT = 0x456B4, ROM_PAD_SURFACE_INIT = 0x4570A, ROM_PAD_BOB_INIT = 0x457BC, ROM_PAD_SPLASH_INIT = 0x4590C, ROM_PAD_DIVE_INIT = 0x459CE, ROM_PAD_RIPPLE_INIT = 0x45AD0,
    TPL_PAD_TIMER = 0x456DE, TPL_PAD_SURFACE = 0x45734, TPL_SPLASH_A = 0x45948, TPL_SPLASH_B = 0x4595C, TPL_SPLASH_C = 0x45B02, TPL_SPLASH_D = 0x45B16,
    PAD_LAYER = 0x62, SPLASH_OFFSET_X = 0x14, SPLASH_OFFSET_Y = 5
};

/* the sprite that was spawned last in the container (the original's a2) */
/* the sprite just spawned into the first list */
static SpriteActorData *latest_sprite(Object *self) { return &self->data.container.list_a->data.sprite_actor; }
/* holds the sprite on frame 0 */
static void sprite_first_frame(SpriteActorData *s) { s->timer = 0; s->frame_request = 0; }
/* offsets the sprite */
static void sprite_shift(SpriteActorData *s) { s->offset_x = (int8_t)(s->offset_x + SPLASH_OFFSET_X); s->offset_y = (int8_t)(s->offset_y + SPLASH_OFFSET_Y); }

static void pad_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x456B4 */
    (void)link;
    o->cull_flags = OWNER_CULL_NEVER; o->layer = PAD_LAYER;
    o->events &= ~(uint32_t)EV(1, 3);
    container_spawn_in_list_a(self, TPL_PAD_TIMER, o);
}
static void pad_surface_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x4570A: the surface keeps the actor in its owner field */
    (void)link;
    o->cull_flags = 0;
    container_spawn_in_list_a(self, TPL_PAD_SURFACE, o);
}
static void pad_bob_init(Object *self, Object **link, OwnerState *o) { (void)link; (void)o; sprite_first_frame(latest_sprite(self)); }          /* ROM 0x457BC */
static void pad_splash_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x4590C */
    (void)link;
    o->events &= ~(uint32_t)EV(0, 1);
    container_spawn_in_list_a(self, TPL_SPLASH_A, o);
    container_spawn_in_list_a(self, TPL_SPLASH_B, o);
    sprite_shift(latest_sprite(self));
}
static void pad_dive_init(Object *self, Object **link, OwnerState *o) { (void)link; (void)o; sprite_first_frame(latest_sprite(self)); }          /* ROM 0x459CE */
static void pad_ripple_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x45AD0 */
    SpriteActorData *s;
    (void)link;
    sprite_first_frame(latest_sprite(self));
    container_spawn_in_list_a(self, TPL_SPLASH_D, o);
    s = latest_sprite(self);
    s->frame_request = 1;
    sprite_shift(s);
}

/* ROM 0x455EC (callback of the lily pad's surface, template 0x45734): the pad notes who stands on it, Meeko (character 2) with event (0, 1),
 * a fallen leaf platform (character 6) with (0, 0) */
static void pad_surface_callback(Surface *surface, OwnerState *actor) {
    if (actor->character_id == 2) floating_log_surface_hold(surface->owner, actor, OWNER_EVENT_BYTE_BIT(0, 1));
    else if (actor->character_id == 6) floating_log_surface_hold(surface->owner, actor, OWNER_EVENT_BYTE_BIT(0, 0));
}

void objscripts_register_water_props(void) {
    surface_callback_register(0x455EC, pad_surface_callback);
    script_register(ROM_PAD_INIT, pad_init);             script_register(ROM_PAD_SURFACE_INIT, pad_surface_init);
    script_register(ROM_PAD_BOB_INIT, pad_bob_init);     script_register(ROM_PAD_SPLASH_INIT, pad_splash_init);
    script_register(ROM_PAD_DIVE_INIT, pad_dive_init);   script_register(ROM_PAD_RIPPLE_INIT, pad_ripple_init);
}
