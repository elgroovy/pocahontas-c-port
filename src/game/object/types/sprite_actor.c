#include "object/types/sprite_actor.h"
#include "object/anim.h"
#include "gfx/sprite.h"
#include "game.h"

enum { FRAME_RELOAD = 0x8000, TEMPLATE_ANIM = 0xC, TEMPLATE_BIAS = 0x10, TEMPLATE_HOLD = 0x11, TEMPLATE_EVENT = 0x12,
       DEBUG_COLOUR_UPDATE = 0x0F0F, DEBUG_COLOUR_DONE = 0x0080 };

/* the actor's data */
static SpriteActorData *data_of(Object *o) { return &o->data.sprite_actor; }

/* ROM address of a frame's 10 byte entry */
static uint32_t entry_of(const SpriteActorData *a, unsigned frame) { return a->anim + ANIM_ENTRIES + frame * ANIM_ENTRY_SIZE; }

/* is the animation's box on screen */
static int in_view(const SpriteActorData *a, int with_offset) {
    int16_t x = (int16_t)(gs.actor_origin_x + (with_offset ? a->offset_x : 0) - gs.camera_x);
    int16_t y = (int16_t)(gs.actor_origin_y + (with_offset ? a->offset_y : 0) - gs.camera_y);
    return anim_box_visible(a->anim, x, y);
}

/* Makes frame f current (both frame words), mirrors it into the owner and points at its entry. */
/* makes a frame current */
static void select_frame(SpriteActorData *a, OwnerState *owner, unsigned f, int streamed) {
    a->frame_request = a->frame_current = (uint16_t)f;
    if (!streamed) owner->frame_flags = (uint8_t)f;                 /* streamed actors leave the owner's frame mirror alone */
    a->frame_entry = entry_of(a, f);
}

/* Steps to frame f, skipping "jump" entries (duration 0x7F), then loads its duration. Returns 1 when the frame's tiles must be uploaded.
 * The off-screen clock (ROM 0x75FD4) and both clocks of the streamed variant (0x78202) read the duration byte relative to the header
 * instead of the entry: kept as in the ROM. */
static void advance_to(SpriteActorData *a, OwnerState *owner, unsigned f, int on_screen, int streamed) {
    unsigned frames = rom16(a->anim);
    for (;;) {
        uint32_t at = entry_of(a, f) - ((on_screen && !streamed) ? 0 : ANIM_ENTRIES);
        select_frame(a, owner, f, streamed);
        if ((rom8(at) & ANIM_DURATION_MASK) != ANIM_DURATION_JUMP) break;
        f = f + 1 < frames ? f + 1 : 0;
    }
    a->timer = (uint8_t)((rom8(a->frame_entry) & ANIM_DURATION_MASK) + a->timer_bias);
}

/* The animation clock shared by the on- and off-screen handlers. Returns 1 when a new frame's tiles must be uploaded. */
/* the animation step: requested frame, or timer countdown, looping and the end event */
static int animate(SpriteActorData *a, OwnerState *owner, int on_screen, int streamed) {
    unsigned frames = rom16(a->anim), next;
    if (a->frame_current != a->frame_request) {                      /* script requested a frame: no timer reload (ROM 0x75D4C) */
        unsigned f = (int16_t)a->frame_request < 0 ? 0 : a->frame_request;
        select_frame(a, owner, f, streamed);
        return 1;
    }
    if (!a->timer) return 0;
    if (--a->timer) return 0;
    next = (unsigned)a->frame_current + 1;
    if (next >= frames) {
        if (!(a->event_bit & 0x80)) owner->events |= 1u << (a->event_bit & 31);
        if (a->flags & SPRITE_ACTOR_HOLD) return 0;                  /* hold the last frame forever */
        next = 0;
    }
    advance_to(a, owner, next, on_screen, streamed);
    return 1;
}

/* ROM 0x75C2C (streamed variant 0x78112: no debug colours, no frame mirror, no palette refresh, no position offset) */
static int update_impl(Object *self, Object **link, OwnerState *owner, int streamed) {
    SpriteActorData *a = data_of(self); (void)link;
    if (!streamed) gfx_debug_flash(DEBUG_COLOUR_UPDATE);
    sprite_layer_begin(owner->layer);
    if (!streamed) owner->frame_flags |= OWNER_FRAME_CHANGED;
    if (animate(a, owner, 1, streamed)) anim_frame_upload(a->frame_entry, a->tile_attr);
    if (!in_view(a, !streamed)) {
        self->handler = streamed ? objtype_streamed_sprite_actor_offscreen_handler : objtype_sprite_actor_offscreen_handler;
        anim_resources_release(a);
        return OBJECT_NEXT;
    }
    if (!streamed && gs.actor_palette_refresh) {                     /* ROM 0x75CE4: re-acquire the palette (it may have been remapped) */
        uint8_t f; uint16_t t = anim_palette_acquire(a->anim, &f);
        a->flags = (uint8_t)((a->flags & ~SPRITE_ACTOR_PALETTE) | f);
        a->tile_attr = (uint16_t)((a->tile_attr & ~0x6000) | (t & 0x6000));
    }
    anim_emit_frame(a, owner);
    gs.actors_drawn++;
    if (!streamed) gfx_debug_flash(DEBUG_COLOUR_DONE);
    return OBJECT_NEXT;
}
/* ROM 0x75C2C: per frame update of a sprite actor (type 7) */
int objtype_sprite_actor_update(Object *self, Object **link, OwnerState *owner) { return update_impl(self, link, owner, 0); }
/* ROM 0x78112: per frame update of a streamed sprite actor (type 8) */
int objtype_streamed_sprite_actor_update(Object *self, Object **link, OwnerState *owner) { return update_impl(self, link, owner, 1); }

/* ROM 0x75EE2 / 0x78376 */
static int offscreen_impl(Object *self, Object **link, OwnerState *owner, int streamed) {
    SpriteActorData *a = data_of(self);
    if (in_view(a, !streamed)) {
        uint8_t f; a->tile_attr = anim_resources_acquire(a->anim, &f); a->flags |= f;
        self->handler = streamed ? objtype_streamed_sprite_actor_update : objtype_sprite_actor_update;
        a->frame_current = streamed ? 0xFFFF : FRAME_RELOAD;
        return update_impl(self, link, owner, streamed);
    }
    animate(a, owner, 0, streamed);
    return OBJECT_NEXT;
}
/* ROM 0x75EE2: type 7 while outside the view: comes back when visible */
int objtype_sprite_actor_offscreen_handler(Object *self, Object **link, OwnerState *owner) { return offscreen_impl(self, link, owner, 0); }
/* ROM 0x78376: type 8 while outside the view: comes back when visible */
int objtype_streamed_sprite_actor_offscreen_handler(Object *self, Object **link, OwnerState *owner) { return offscreen_impl(self, link, owner, 1); }

/* ROM 0x76008 / 0x78478 */
static void init_impl(Object *self, uint32_t template_rom, OwnerState *owner, int streamed) {
    SpriteActorData *a = data_of(self);
    object_init_header(self, template_rom);
    a->anim = rom32(template_rom + TEMPLATE_ANIM) & 0xFFFFFF;
    a->timer_bias = rom8(template_rom + TEMPLATE_BIAS);
    a->flags = rom8(template_rom + TEMPLATE_HOLD) ? SPRITE_ACTOR_HOLD : 0;
    a->event_bit = rom8(template_rom + TEMPLATE_EVENT);
    if (streamed) { a->timer = 1; a->frame_request = 0xFFFF; a->frame_current = 0xFFFE; }
    else {
        a->timer = rom8(a->anim + ANIM_ENTRIES) & ANIM_DURATION_MASK;
        owner->actor = self;
        a->frame_request = owner->initial_frame; owner->initial_frame = 0; owner->frame_flags = 0;
        a->frame_current = FRAME_RELOAD;
    }
    a->offset_x = a->offset_y = 0;
    if (!in_view(a, 0)) {
        self->handler = streamed ? objtype_streamed_sprite_actor_offscreen_handler : objtype_sprite_actor_offscreen_handler;
        a->tile_attr = ANIM_TILE_ATTR_NONE;
        return;
    }
    { uint8_t f; a->tile_attr = anim_resources_acquire(a->anim, &f); a->flags |= f; }
}
/* ROM 0x76008: init of a sprite actor from its template */
void objtype_sprite_actor_init(Object *self, uint32_t template_rom, OwnerState *owner) { init_impl(self, template_rom, owner, 0); }
/* ROM 0x78478: init of a streamed sprite actor from its template */
void objtype_streamed_sprite_actor_init(Object *self, uint32_t template_rom, OwnerState *owner) { init_impl(self, template_rom, owner, 1); }

/* ROM 0x760A0 */
int objtype_sprite_actor_destroy(Object *self, Object **link, OwnerState *owner) {
    anim_resources_release(data_of(self));
    return object_destroy_default(self, link, owner);
}

const ObjectType objtype_streamed_sprite_actor = {
    objtype_streamed_sprite_actor_update, objtype_sprite_actor_destroy, object_suspend_default, object_resume_default, objtype_streamed_sprite_actor_init
};

const ObjectType objtype_sprite_actor = {
    objtype_sprite_actor_update, objtype_sprite_actor_destroy, object_suspend_default, object_resume_default, objtype_sprite_actor_init
};
