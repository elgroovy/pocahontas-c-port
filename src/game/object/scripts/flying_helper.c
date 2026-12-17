/* The flying animal helper of level 1 (spawn groups 0x4DAD4, 0x4DB20, 0x4DB54; ROM 0x4DB7C..0x4E15E): it flies ahead of Pocahontas, waits
 * for her and calls; touching it grants its ability (rule_helpers.c). The templates' rules are decoded into player/player_states_data.c;
 * this file ports the routines the decoder leaves. */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "core/random.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_SPRITE_SWOOP = 0x4DDB2, TPL_SPRITE_HOVER = 0x4DDC6, TPL_TIMER_HOVER = 0x4DE76, TPL_SPRITE_PERCH = 0x4DFA8, TPL_SPRITE_PERCH_CALL = 0x4E040,
    TPL_SPRITE_WAITING = 0x4E160, ROM_WAITING_CALL = 0x4E0C8,
    CHARACTER_FLYER = 0x1A, FLYER_IN_AIR = 4, NEAR_DISTANCE = 0x40, HEIGHT_FIRST = 0x19E, HEIGHT_HIGH = 0x1F6, SWOOP_SPEED = -0x20000,
    DESCENT = 0x4444, CALL_SOUND = 0xF, FIRST_CALL_DELAY = 5, WAITING_SPOT_X = 0x134A
};

static void call_out(void) { if (gs.sfx_enabled) audio_effect_play(CALL_SOUND); }

static int16_t player_distance(int16_t x) {
    int16_t d = (int16_t)((int16_t)(player.object->x >> 16) + player.object->anchor->x - x);
    return d < 0 ? (int16_t)-d : d;
}

static void set_timer(Object *timer, uint16_t span, uint16_t min_frames) {
    int16_t frames = (int16_t)(random_below(span) + min_frames);
    if (timer) timer->data.timer_trigger.timer = frames;
}

static void restart_sprite(Object *sprite) {
    if (sprite) { sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = 0; }
}

static void start_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4DBB0 */
    (void)self; (void)link;
    o->character_id = CHARACTER_FLYER;
    gs.level_event_flags |= FLYER_IN_AIR;
    o->work_2 = FIRST_CALL_DELAY;
    o->work_0 = HEIGHT_FIRST;
}

/* ROM 0x4DCEA: swoops up when Pocahontas is near (or by chance), otherwise hovers */
static void leave_perch_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (player_distance(gs.actor_origin_x) <= NEAR_DISTANCE || random_below(2) == 0) {
        o->events |= EV(1, 6);
        container_spawn_in_list_a(self, TPL_SPRITE_SWOOP, o);
        o->vel_y = SWOOP_SPEED;
        if ((int16_t)(o->y >> 16) != HEIGHT_HIGH && player_distance(gs.actor_origin_x) <= NEAR_DISTANCE) o->work_0 = HEIGHT_HIGH;
    } else {
        o->events |= EV(1, 7);
        container_spawn_in_list_a(self, TPL_SPRITE_HOVER, o);
        o->work_1 = random_below(3);
    }
}

static void hover_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4DE42 */
    (void)link;
    restart_sprite(container_last_spawned());
    set_timer(container_spawn_in_list_a(self, TPL_TIMER_HOVER, o), 0x1E, 0x1E);
}

/* ROM 0x4DE9C: flies, sinking back to its height (work_0) after a swoop, and calls now and then */
static void flight_state(Object *self, Object **link, OwnerState *o) {
    int16_t height = (int16_t)o->work_0, y = (int16_t)(o->y >> 16);
    (void)self; (void)link;
    if (height > y) o->vel_y += DESCENT;
    else if (height < y) { o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | ((uint32_t)o->work_0 << 16)); o->vel_y = 0; }
    o->x += o->vel_x;
    o->y += o->vel_y;
    if (--o->work_2) return;
    call_out();
    o->work_2 = (uint16_t)(random_below(0x3C) + 0x5A);
}

static void gone_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x4DF1E */
    (void)self; (void)link; (void)o;
    gs.group_kill_request = 0xFF;
    gs.level_event_flags &= ~(uint32_t)FLYER_IN_AIR;
}

static void perch_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x4DF7E */
    Object *timer = container_last_spawned();
    (void)link;
    set_timer(timer, 0x28, 0x28);
    container_spawn_in_list_a(self, TPL_SPRITE_PERCH, o);
}
static void perch_call_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4E00C */
    Object *timer = container_last_spawned();
    (void)link;
    set_timer(timer, 0x3C, 0x3C);
    restart_sprite(container_spawn_in_list_a(self, TPL_SPRITE_PERCH_CALL, o));
}

/* ROM 0x4E0C8: while waiting it calls more often the closer Pocahontas is to its spot */
static void waiting_call(Object *self, Object **link, OwnerState *o) {
    int16_t d, base;
    (void)self; (void)link;
    o->cull_flags = OWNER_CULL_NEVER;
    if (--o->work_0) return;
    call_out();
    d = player_distance(WAITING_SPOT_X);
    if (d >= 0x1FF) d = 0x1FF;
    base = (int16_t)(0x9D - (d >> 2));
    o->work_0 = (uint16_t)(base + random_below((uint16_t)(base >> 2)));
}
static void waiting_ctrl(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x4E088 */
    if (!(gs.level_event_flags & FLYER_IN_AIR)) script_run(ROM_WAITING_CALL, self, link, o);
}
static void waiting_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x4E138 */
    (void)link;
    o->character_id = CHARACTER_FLYER;
    container_spawn_in_list_a(self, TPL_SPRITE_WAITING, o);
    o->work_0 = 1;
}

void objscripts_register_flying_helper(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x4DBB0, start_init }, { 0x4DCEA, leave_perch_init }, { 0x4DE42, hover_init }, { 0x4DE9C, flight_state }, { 0x4DF1E, gone_init },
        { 0x4DF7E, perch_init }, { 0x4E00C, perch_call_init }, { 0x4E088, waiting_ctrl }, { 0x4E0C8, waiting_call }, { 0x4E138, waiting_init },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
