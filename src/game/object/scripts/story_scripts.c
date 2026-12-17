/* Object scripts of the story screen (world template 0xA3F0, ROM 0xA430..0xA4FE): a sprite actor (0x2881C2) waits 120 frames, plays its
 * animation and raises event 18 at the end; the controller then spawns a free sprite (blinking eyes) with a sound and starts over. */
#include "object/scripts/scripts.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/owner_state.h"
#include "gfx/sprite_task.h"
#include "core/random.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    EV1 = OWNER_EVENT_BYTE_BIT(1, 2), TPL_STATE = 0xA418, TPL_MARKER = 0xA488, ROM_CTRL = 0xA430, ROM_INIT = 0xA458, ROM_STATE = 0xA49C,
    ROM_ANIM_BLINK = 0x288246, WAIT_FRAMES = 0x78, SPRITE_X = 0xA0, SPRITE_Y = 0xA8, SPRITE_LAYER = 0xC0, SPRITE_BIAS = 6, SOUND_BASE = 0x4D, SOUND_VARIANTS = 2
};

/* ROM 0xA4B4 */
static void spawn_blink(void) {
    SpriteTask *s = sprite_task_spawn(ROM_ANIM_BLINK, SPRITE_X, SPRITE_Y, 0, SPRITE_LAYER);
    if (s) s->sa.timer_bias = SPRITE_BIAS;
    if (gs.sfx_enabled) audio_effect_play((uint8_t)(random_below(SOUND_VARIANTS) + SOUND_BASE));
}
/* ROM 0xA430: story narrator controller: on event 1 spawns the blink and enters the next state */
static void ctrl(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (o->events & EV1) spawn_blink();
    if (o->events & EV1) container_enter_template(self, TPL_STATE, o);
}
/* ROM 0xA458: story narrator init: starts the delay and spawns the marker sprite, held on frame 0 */
static void init(Object *self, Object **link, OwnerState *o) {
    Object *marker; (void)link;
    o->work_0 = WAIT_FRAMES;
    marker = container_spawn_in_list_a(self, TPL_MARKER, o);
    o->scratch_obj = marker;
    if (marker) { marker->data.sprite_actor.timer = 0; marker->data.sprite_actor.frame_request = 0; }
    o->events &= ~EV1;
}
/* ROM 0xA49C: story narrator state script: starts the marker's animation when the delay ends */
static void state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (o->work_0 && --o->work_0 == 0 && o->scratch_obj) o->scratch_obj->data.sprite_actor.timer = 1;
}

void objscripts_register_story(void) { script_register(ROM_CTRL, ctrl); script_register(ROM_INIT, init); script_register(ROM_STATE, state); }
