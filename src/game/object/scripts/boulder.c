/* The boulder of level 1 that Pocahontas pushes until it drops into the water (spawn group 0x49D86, ROM 0x49DF6..0x4A27A). The templates'
 * rules are decoded into player/player_states_data.c; this file ports the routines the decoder leaves. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/anim.h"
#include "collision/ground.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_BOULDER_SPRITE = 0x49E72, ROM_BOULDER_ANIM = 0x4500A,
    CHARACTER_BOULDER = 0x88, GRAVITY = 0x3333, FALL_SPEED = 0x60000, ROLL_SOUND_SPEED = 0x2000, ROLL_SOUND = 0x27, SPLASH_SOUND = 0x25,
    FRICTION_FALL = 0x5555, ROM_BOULDER_TOP = 0x49EAC, FRICTION_PUSH = 0x111, EVENT_BIT_WATER_LINE = 0x16
};

static void collide(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                       /* ROM 0x78F0A */

/* ROM 0x4A2A8: turns the boulder by the distance rolled and keeps the rolling sound going while it is fast enough */
static void roll(OwnerState *o) {
    int32_t v = o->vel_x;
    uint32_t speed = v < 0 ? (uint32_t)-v : (uint32_t)v;
    o->log_travel = (int32_t)((uint32_t)o->log_travel + (uint32_t)v);
    if (speed >= ROLL_SOUND_SPEED) {
        if (!gs.log_rolling) { gs.log_rolling = 0xFF; if (gs.sfx_enabled) audio_effect_play(ROLL_SOUND); }
    } else if (gs.log_rolling) gs.log_rolling = 0;                  /* the ROM also stops the looping sound here (audio op 12) */
    if (o->log_sprite && o->log_frames) {
        uint16_t turn = (uint16_t)((uint16_t)((uint32_t)o->log_travel >> 16) >> 2);
        o->log_sprite->data.sprite_actor.frame_request = (uint16_t)(turn % o->log_frames);
    }
}

static void fall(OwnerState *o) {
    o->vel_y += GRAVITY;
    if (o->vel_y >= FALL_SPEED) o->vel_y = FALL_SPEED;
}

static void apply_friction(OwnerState *o, int32_t step) {
    int32_t v = o->vel_x;
    if (v > 0) { v -= step; if (v < 0) v = 0; }
    else if (v < 0) { v += step; if (v >= 0) v = 0; }
    o->vel_x = v;
}

/* which side of the boulder is blocked while it rolls */
static void remember_direction(OwnerState *o) {
    if (o->vel_x < 0) o->log_moving_left = 1; else o->log_moving_right = 1;
    o->roll_velocity = o->vel_x;
}

static void setup_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x49E16 */
    Object *sprite;
    (void)link;
    o->character_id = CHARACTER_BOULDER;
    o->cull_flags = 0;
    gs.boulder_splashed = 0;
    sprite = container_spawn_in_list_a(self, TPL_BOULDER_SPRITE, o);
    if (sprite) {
        SpriteActorData *a = &sprite->data.sprite_actor;
        a->timer = 0; a->frame_request = 0;
        o->log_sprite = sprite;
        o->log_frames = rom16(a->anim);
    }
    o->log_moving_right = 0; o->log_moving_left = 1; o->roll_velocity = 0;
}

static void fall_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49F20 */
    (void)self; (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    o->events &= ~(uint32_t)(EV(0, 2) | EV(1, 6) | EV(1, 1) | EV(3, 2));
}
/* ROM 0x49F3C: falls until it reaches the water line, where it splashes and is gone */
static void fall_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    fall(o);
    roll(o);
    player_trigger_line_find(o, EVENT_BIT_WATER_LINE, 0);
    if ((o->events & EV(1, 6)) && !gs.boulder_splashed) {
        o->events |= EV(0, 2);
        gs.boulder_splashed = 0xFF;
        effect_splash_spawn((int16_t)(o->x >> 16), (int16_t)(o->y >> 16));
        gs.log_rolling = 0;                                          /* the ROM also stops the rolling sound (audio op 12) */
        if (gs.sfx_enabled) audio_effect_play(SPLASH_SOUND);
        gs.group_kill_request = 0xFF;
    }
    collide(o);
}

static void drop_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x49FFA */
    (void)self; (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    o->events &= ~(uint32_t)(EV(1, 6) | EV(1, 1) | EV(3, 2));
}
static void drop_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4A008 */
    (void)self; (void)link;
    fall(o);
    roll(o);
    if (!anim_box_visible(ROM_BOULDER_ANIM, (int16_t)(gs.actor_origin_x - gs.camera_x), (int16_t)(gs.actor_origin_y - gs.camera_y)))
        gs.group_kill_request = 0xFF;
    collide(o);
}

static void settle_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x4A0D6 */
    (void)self; (void)link;
    apply_friction(o, FRICTION_FALL);
    collide(o);
    if (o->vel_x != 0) o->events |= EV(1, 5);                      /* moving: the controller lets it roll */
}
/* ROM 0x49DAE (contact routine of the actor definition): whoever comes down on the rock's top is stopped sideways */
static void rock_hit_response(OwnerState *self, OwnerState *other) {
    (void)self;
    if (other->ground_ref == ROM_BOULDER_TOP && other->vel_y > 0) other->vel_x = 0;
}

static void push_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x4A19E, 0x4A274: only sets a byte no code reads */
    (void)self; (void)link; (void)o;
}
static void push_right_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x4A1A4 */
    (void)self; (void)link;
    roll(o);
    collide(o);
    apply_friction(o, FRICTION_PUSH);
    if (o->vel_x != 0) remember_direction(o);
    else o->events &= ~(uint32_t)EV(1, 5);
}
static void push_left_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4A27A */
    (void)self; (void)link;
    roll(o);
    collide(o);
    if (o->vel_x != 0) remember_direction(o);
}

void objscripts_register_boulder(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x49E16, setup_init }, { 0x49F20, fall_init }, { 0x49F3C, fall_state }, { 0x49FFA, drop_init }, { 0x4A008, drop_state },
        { 0x4A0D6, settle_state }, { 0x4A19E, push_init }, { 0x4A1A4, push_right_state }, { 0x4A274, push_init }, { 0x4A27A, push_left_state },
    };
    unsigned i;
    hit_response_register(0x49DAE, rock_hit_response);
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
