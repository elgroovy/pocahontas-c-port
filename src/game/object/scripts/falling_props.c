/* The falling leaf platforms and the splash they make (level 1, ROM 0x46826..0x46CFE, group definition child 0x46826): a platform that is hit a few
 * times, then drops into the water. The templates are decoded into player/player_states_data.c; this file ports the tails the decoder leaves. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "collision/ground.h"
#include "gfx/sprite_task.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "level/trigger_lines.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    ROM_LEAF_INIT = 0x4685A, ROM_LEAF_RISE_INIT = 0x468E4, ROM_LEAF_RISE_STATE = 0x468F0, ROM_LEAF_HOVER_STATE = 0x469A4, ROM_LEAF_TWITCH_STATE = 0x46A3A,
    ROM_LEAF_SHAKE_INIT = 0x46A6E, ROM_LEAF_HIT_INIT = 0x46AF2, ROM_LEAF_LAUNCH_INIT = 0x46B82, ROM_LEAF_FALL_STATE = 0x46BC6, ROM_LEAF_SPLASH = 0x46BF8,
    ROM_LEAF_SINK_STATE = 0x46C98,
    TPL_LEAF_TIMER = 0x4689E, TPL_LEAF_FX_SHAKE = 0x46A94, TPL_LEAF_FX_HIT = 0x46B1E, TPL_LEAF_FX_LAUNCH = 0x46C22,
    CHARACTER_LEAF = 6, LEAF_LAYER = 0x6C, LEAF_HITS = 4, LEAF_RISE_SPEED = 5,
    LEAF_LAUNCH_VEL_Y = (int32_t)0xFFFC0004, LEAF_LAUNCH_VEL_X_A = 0x1AAAA, LEAF_LAUNCH_VEL_X_B = 0x35555, LEAF_GRAVITY = 0x5555, LEAF_FALL_SPEED = 0x100000,
    EVENT_BIT_LEAF_LINE = 0x19, LEAF_LINE_Y_OFFSET = 0xC, SOUND_SPLASH = 0x25,
    TPL_AFTER_SPLASH_A = 0x4588E, TPL_SPLASH_SPRITE_A = 0x458BE, TPL_AFTER_SPLASH_B = 0x45A3C, TPL_SPLASH_SPRITE_B = 0x45A6C,
    ROM_ANIM_SPLASH = 0x4BCCA, SPLASH_ATTR = 0x8000, SPLASH_LAYER = 0xC8
};

/* ROM 0x70AA4: a splash animation at (x, y) as a free sprite */
void effect_splash_spawn(int16_t x, int16_t y) { sprite_task_spawn(ROM_ANIM_SPLASH, x, y, SPLASH_ATTR, SPLASH_LAYER); }

static void collide(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                       /* ROM 0x78F0A */
static void fall_step(OwnerState *o) {                                                                /* gravity 0x5555, capped at 0x100000 */
    o->vel_y += LEAF_GRAVITY; if (o->vel_y >= LEAF_FALL_SPEED) o->vel_y = LEAF_FALL_SPEED;
}
/* holds its sprite on frame 0 */
static void sprite_first_frame(Object *self) {
    SpriteActorData *s = &self->data.container.list_a->data.sprite_actor;
    s->timer = 0; s->frame_request = 0;
}

static void leaf_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4685A */
    (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    gs.leaf_platform = o;
    o->character_id = CHARACTER_LEAF;
    o->base_attr ^= OWNER_HFLIP;
    o->layer = LEAF_LAYER;
    o->events &= ~(uint32_t)EV(1, 3);
    container_spawn_in_list_a(self, TPL_LEAF_TIMER, o);
    o->hits_left = LEAF_HITS;
}
static void leaf_rise_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x468E4 */
    (void)self; (void)link;
    o->vel_y = (int32_t)(((uint32_t)o->vel_y & 0xFFFF) | ((uint32_t)LEAF_RISE_SPEED << 16));
}
static void leaf_collide_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; collide(o); }   /* ROM 0x468F0 / 0x469A4 */
static void leaf_twitch_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->events &= ~(uint32_t)EV(0, 3); }   /* ROM 0x46A3A */
static void leaf_shake_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x46A6E */
    (void)link;
    o->character_id = 0;
    container_spawn_in_list_a(self, TPL_LEAF_FX_SHAKE, o);
    sprite_first_frame(self);
}
static void leaf_hit_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x46AF2 (after the sound) */
    (void)link;
    if (--o->hits_left == 0) o->events |= EV(0, 0);
    o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_LEAF_FX_HIT, o);
}
static void leaf_launch_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x46B82 */
    (void)link;
    o->vel_y = LEAF_LAUNCH_VEL_Y;
    o->vel_x = (o->events & EV(0, 0)) ? LEAF_LAUNCH_VEL_X_A : LEAF_LAUNCH_VEL_X_B;
    container_spawn_in_list_a(self, TPL_LEAF_FX_LAUNCH, o);
}
static void leaf_fall_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x46BC6 */
    (void)self; (void)link;
    fall_step(o);
    collide(o);
    gs.leaf_water_line = player_trigger_line_find(o, EVENT_BIT_LEAF_LINE, LEAF_LINE_Y_OFFSET);
}
static void leaf_splash(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x46BF8: it landed on the water line */
    (void)self; (void)link;
    effect_splash_spawn((int16_t)(o->x >> 16), (int16_t)trigger_lines_u16(gs.leaf_water_line + 2));
    if (gs.sfx_enabled) audio_effect_play(SOUND_SPLASH);
}
static void leaf_sink_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x46C98 */
    (void)self; (void)link;
    fall_step(o);
    collide(o);
}

/* ---- the figures that follow a fallen platform (templates 0x4583C, 0x4588E, 0x459DA, 0x45A3C) ---- */
static void splash_a_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x45854 */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_AFTER_SPLASH_A, o); }
}
static void splash_a_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x45870 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); container_spawn_in_list_a(self, TPL_SPLASH_SPRITE_A, o);
}
static void splash_b_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x459F2 */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_AFTER_SPLASH_B, o); }
}
static void splash_b_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x45A0E */
    Object *sprite;
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    sprite = container_spawn_in_list_a(self, TPL_SPLASH_SPRITE_B, o);
    if (!sprite) return;
    sprite->data.sprite_actor.offset_x = (int8_t)(sprite->data.sprite_actor.offset_x + 0x14);
    sprite->data.sprite_actor.offset_y = (int8_t)(sprite->data.sprite_actor.offset_y + 5);
    sprite->data.sprite_actor.frame_request = 1;
}
static void after_splash(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }   /* ROM 0x458A6, 0x458A8, 0x45A54, 0x45A56 */

/* ROM 0x467FA (contact routine of group 0x467D2): raises an event on the platforms' watcher, by who touched it; Meeko is turned to face right */
static void platforms_contact(OwnerState *self, OwnerState *other) {
    if (other->character_id == 2) { self->events |= OWNER_EVENT_BYTE_BIT(0, 3); other->base_attr &= (uint16_t)~OWNER_HFLIP; }
    else if (other->character_id == 1) self->events |= OWNER_EVENT_BYTE_BIT(0, 2);
}

void objscripts_register_falling_props(void) {
    hit_response_register(0x467FA, platforms_contact);
    script_register(0x45854, splash_a_ctrl); script_register(0x45870, splash_a_init);
    script_register(0x458A6, after_splash); script_register(0x458A8, after_splash);
    script_register(0x459F2, splash_b_ctrl); script_register(0x45A0E, splash_b_init);
    script_register(0x45A54, after_splash); script_register(0x45A56, after_splash);
    script_register(ROM_LEAF_INIT, leaf_init);               script_register(ROM_LEAF_RISE_INIT, leaf_rise_init);
    script_register(ROM_LEAF_RISE_STATE, leaf_collide_state); script_register(ROM_LEAF_HOVER_STATE, leaf_collide_state);
    script_register(ROM_LEAF_TWITCH_STATE, leaf_twitch_state); script_register(ROM_LEAF_SHAKE_INIT, leaf_shake_init);
    script_register(ROM_LEAF_HIT_INIT, leaf_hit_init);       script_register(ROM_LEAF_LAUNCH_INIT, leaf_launch_init);
    script_register(ROM_LEAF_FALL_STATE, leaf_fall_state);   script_register(ROM_LEAF_SPLASH, leaf_splash);
    script_register(ROM_LEAF_SINK_STATE, leaf_sink_state);
}
