/* Reaching full health (ROM 0x71ADE, group 0x71B0A..0x71C78): the pad locks, an effect plays beside Pocahontas, then the health icon is
 * hidden again and she is free. */
#include "player/player.h"
#include "object/world.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_EFFECT_GROUP = 0x71B0A, TPL_EFFECT_SECOND = 0x71C08, TPL_SPRITE_FIRST = 0x71BF4, TPL_SPRITE_SECOND = 0x71C4C, SCRIPT_GROUP_END = 0x77524,
    BESIDE = 0x54, ABOVE = 0x20, SOUND_EFFECT = 0x48, HEALTH_HIDDEN = 0xFF
};

/* ROM 0x71ADE */
void player_full_health_reached(void) {
    if (!world_spawn(TPL_EFFECT_GROUP) || !player.object) return;
    player.object->input_locked = 0xFF;
    player.object->events &= 0xFFFFF000u;
}

static void first_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x71B4A */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_EFFECT_SECOND, o); }
}
/* ROM 0x71B66: placed beside her, on the side she faces */
static void first_init(Object *self, Object **link, OwnerState *o) {
    const OwnerState *p = player.object;
    int16_t x, y;
    (void)link;
    o->character_id = 0; o->state_id = 0; o->events &= ~(uint32_t)EV(1, 2); o->cull_flags = OWNER_CULL_NEVER;
    x = (int16_t)((int16_t)(p->x >> 16) + p->anchor->x + ((p->base_attr & 0x800) ? -BESIDE : BESIDE));
    y = (int16_t)((int16_t)(p->y >> 16) + p->anchor->y - ABOVE);
    o->base_attr = p->base_attr;
    o->x = (int32_t)(((uint32_t)o->x & 0xFFFF) | ((uint32_t)(uint16_t)x << 16));
    o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | ((uint32_t)(uint16_t)y << 16));
    gs.actor_origin_x = x; gs.actor_origin_y = y;
    container_spawn_in_list_a(self, TPL_SPRITE_FIRST, o);
    if (gs.sfx_enabled) audio_effect_play(SOUND_EFFECT);
}
/* ROM 0x71C20, 0x71C60 */
static void second_ctrl(Object *self, Object **link, OwnerState *o) {
    if (!(o->events & EV(1, 2))) return;
    if (player.object) player.object->input_locked = 0;
    player.health = HEALTH_HIDDEN;
    script_run(SCRIPT_GROUP_END, self, link, o);
}
static void second_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x71C2E */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); container_spawn_in_list_a(self, TPL_SPRITE_SECOND, o);
}

void objscripts_register_full_health(void) {
    script_register(0x71B4A, first_ctrl); script_register(0x71B66, first_init);
    script_register(0x71C20, second_ctrl); script_register(0x71C2E, second_init);
}
