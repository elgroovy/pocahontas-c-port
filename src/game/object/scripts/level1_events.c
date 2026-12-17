/* Level 1 event objects whose rules are decoded into player/player_states_data.c, with the routines the decoder leaves: the spots that
 * need an animal's ability (ROM 0x564FA, 0x56912), the scene at the end of the level (0x617DE..0x61A04) and a twig debris variant (0x61F14). */
#include "object/scripts/scripts.h"
#include "object/object_data.h"
#include "object/script.h"
#include "object/owner_motion.h"
#include "collision/ground.h"
#include "gfx/fade.h"
#include "states/states.h"
#include "object/types/spawn_group.h"
#include "assets/bhc3_blocks.h"
#include "text/text.h"
#include "player/player.h"
#include "meeko/meeko.h"
#include "level/level_hints.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ABILITY_GLIDE = 0x80, ABILITIES_PAST_GAP = 0x28, ROM_WIND_GUIDE_START = 0x5535A, GLIDE_HINT_FRAMES = 0xE10,
    STATE_PLAYER_STANDING = 2, STATE_PLAYER_WALKING = 4, PLAYER_EVENT_REMINDER = 0x20000000, MEEKO_RETURNS_FROM_X = 0x600,
    END_SCENE_X = 0x1B0C, ROM_END_SCENE_GRAPHICS = 0x3844E0, EVENT_GRAPHICS_LOADED = EV(0, 2), TPL_WARRIOR = 0x61906,
    TPL_POWHATAN = 0x61A06, ROM_END_SCENE_STEPS = 0x61A1A, TPL_PLAYER_SCRIPTED = 0x4ED20, PLAYER_EVENT_SCRIPTED = EV(0, 6),
    TPL_SCRIPTED_CAMERA = 0x4ED58, TPL_WALK_ARRIVE = 0x4F074, TPL_SPRITE_WALK_START = 0x4F060, TPL_SPRITE_WALK_ARRIVE = 0x4F12C, TPL_PAUSE_TIMER = 0x61AF6,
    ROM_STEP_FADE_OUT = 0x61B4A, MEEKO_BONUS_ITEMS = 12,
    CHARACTER_TWIG = 0x2C, TPL_TWIG_SPRITE = 0x61F4C
};

static void restart_sprite(Object *sprite, uint16_t frame) {
    if (sprite) { sprite->data.sprite_actor.timer = 0; sprite->data.sprite_actor.frame_request = frame; }
}

/* true when Pocahontas, walking right, is inside the 8 x 0x64 box above the object */
static int player_passes(const OwnerState *o) {
    const OwnerState *p = player.object;
    int16_t x0 = (int16_t)((int16_t)(o->x >> 16) - 4), y0 = (int16_t)((int16_t)(o->y >> 16) - 0x64);
    int16_t px = (int16_t)((int16_t)(p->x >> 16) + 0xC), py = (int16_t)(p->y >> 16);
    if (p->vel_x <= 0) return 0;
    return !(x0 > px || (int16_t)(x0 + 8) < px || y0 > py || (int16_t)(y0 + 0x64) < py);
}

static void glide_spot_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x56558 */
    if (gs.player_flags & ABILITY_GLIDE) { o->events |= EV(1, 5); gs.hints[HINT_GLIDE].done = 0xFF; return; }
    if (!player_passes(o)) return;
    if (!gs.hints[HINT_GLIDE].frames && !gs.hints[HINT_GLIDE].done) gs.hints[HINT_GLIDE].frames = GLIDE_HINT_FRAMES;
    script_run(ROM_WIND_GUIDE_START, self, link, o);
}

static void gap_spot_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x5697C */
    OwnerState *p = player.object;
    if (!player_passes(o)) return;
    if (~gs.player_flags & ABILITIES_PAST_GAP) { script_run(ROM_WIND_GUIDE_START, self, link, o); return; }
    if (p->state_id != STATE_PLAYER_WALKING && p->state_id != STATE_PLAYER_STANDING) return;
    o->events |= EV(1, 5);
    p->events |= PLAYER_EVENT_REMINDER;
    if (!meeko.not_in_level && (int16_t)(p->x >> 16) >= MEEKO_RETURNS_FROM_X) { meeko.appear_pending = 1; meeko.not_in_level = 1; }
}

static void scene_wait_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x61826 */
    (void)self; (void)link; (void)o;
    restart_sprite(container_last_spawned(), 0);
}
static void scene_wait_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x61830 */
    const OwnerState *p = player.object;
    (void)self; (void)link;
    if ((int16_t)((int16_t)(p->x >> 16) + p->anchor->x - END_SCENE_X) >= 0) o->events |= EV(0, 1);
}

static void scene_load_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x618A4 */
    (void)link;
    player.object->events &= 0xFFFFF000u;
    player.object->input_locked = 1;
    bhc3_block_load(ROM_END_SCENE_GRAPHICS);
    o->events |= EVENT_GRAPHICS_LOADED;                 /* the original's background job raises it when the block is decoded */
    restart_sprite(container_spawn_in_list_a(self, TPL_WARRIOR, o), 0);
}
static void scene_load_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x618EE */
    (void)self; (void)link;
    if (player.object->state_id == 1) o->events |= EV(1, 5);
}

static void powhatan_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x61948 */
    (void)link;
    text_message_reset_ended();
    player.object->spawn_list_b = ROM_END_SCENE_STEPS;                                                 /* ROM 0x4EC4A: hand her over to */
    player.next_state_tpl = TPL_PLAYER_SCRIPTED;                                                       /* the scripted scene */
    player.object->events |= PLAYER_EVENT_SCRIPTED;
    player.switch_lock++;
    o->kept_sprite = container_spawn_in_list_a(self, TPL_POWHATAN, o);
    o->events &= ~(uint32_t)EV(1, 2);
    restart_sprite(o->kept_sprite, 0);
    gs.powhatan_gesture = 0x7FFF;
    text_message_reset_ended();
}
static void powhatan_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x6199A */
    int16_t gesture = (int16_t)gs.powhatan_gesture;
    (void)self; (void)link;
    if (!o->kept_sprite) return;
    if (gesture > 0xA) restart_sprite(o->kept_sprite, 0);
    else if (gesture > 0) restart_sprite(o->kept_sprite, 1);
    else { o->kept_sprite->data.sprite_actor.timer = 1; o->kept_sprite = 0; }
}

static void twig_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x61F2E */
    (void)link;
    o->character_id = CHARACTER_TWIG;
    container_spawn_in_list_a(self, TPL_TWIG_SPRITE, o);
}

/* ROM 0x449CA (pushable block): makes the block the owner of its moving surface, which the surface object already does here */
static void block_surface_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }

/* ---- the walk after the end scene: Pocahontas follows the step table at 0x61A1A (ROM 0x4ED20..0x4F12C, 0x61AA6..0x61BE2). A step is 12 bytes:
 * a template to enter, or (negative) a routine to run at once, then two longs stored at actor +0x62 and +0x66 ---- */
static Object *walk_sprite;                              /* -0x6C72: the sprite of the walk, for its animation length */
static void walk_move(OwnerState *o) { collision_move_actor(o, -16, -32, 16, 0); }                     /* ROM 0x78F0A */

/* ROM 0x4ED94 */
static void next_step(Object *self, OwnerState *o) {
    o->events &= ~(uint32_t)(EV(0, 0) | EV(0, 1));
    for (;;) {
        uint32_t p = o->spawn_list_b, step = rom32(p);
        o->spawn_list_b = p + 12;
        o->work_0 = rom16(p + 4); o->work_1 = rom16(p + 6); o->work_2 = rom16(p + 8); o->work_3 = rom16(p + 10);
        if (!(step & 0x80000000u)) { container_enter_template(self, step, o); return; }
        if ((step & 0xFFFFFF) == ROM_STEP_FADE_OUT) fade_start(FADE_TO_BLACK, 0, 0, 0x40, 4);       /* ROM 0x61B4A */
    }
}

static void scripted_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x4ED3A */
    (void)link; o->events &= ~(uint32_t)(EV(0, 0) | EV(0, 1)); container_spawn_in_list_a(self, TPL_SCRIPTED_CAMERA, o);
}
static void walk_idle(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }   /* ROM 0x4ED38, 0x4ED92, 0x61BBC */
static void first_step_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4ED86 */
    (void)link; if (!(o->events & EV(0, 0))) next_step(self, o);
}

static void walk_start_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4F006 */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_WALK_ARRIVE, o); }
}
static void walk_start_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x4F022 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2); walk_sprite = container_spawn_in_list_a(self, TPL_SPRITE_WALK_START, o);
}
static void walk_start_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x4F044 */
    (void)self; (void)link; owner_approach(o, &o->vel_x, 0x10000, 0x1800, 1); walk_move(o);
}
static void walk_arrive_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x4F08C */
    (void)link; if (o->events & EV(0, 0)) next_step(self, o);
}
static void walk_arrive_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x4F098 */
    (void)link; o->events &= ~(uint32_t)EV(1, 2);
    container_spawn_in_list_a(self, TPL_SPRITE_WALK_ARRIVE, o);
    gs.powhatan_gesture = 0x7FFF;
}
/* ROM 0x4F674: the speed with which `distance` is covered in a whole number of the walk animation's cycles; also gives the frames that are
 * left at the present speed */
static int32_t stride_speed(int16_t distance, int32_t speed, uint16_t *frames_left) {
    uint32_t anim, frame; int16_t i, frames, total = 0, ticks, per_tick = (int16_t)(speed >> 8);
    *frames_left = per_tick ? (uint16_t)(((int32_t)distance * 256) / per_tick) : 0;       /* the original traps on a zero speed */
    if (!walk_sprite || !per_tick) return speed >> 8;
    anim = walk_sprite->data.sprite_actor.anim; frames = (int16_t)rom16(anim); frame = anim + 0xC;
    for (i = 0; i < frames; i++, frame += 0xA) total = (int16_t)(total + rom8(frame));
    if (!total) return speed >> 8;
    ticks = (int16_t)(*frames_left + (total >> 2));
    ticks = (int16_t)((ticks / total) * total);
    if (!ticks) return speed >> 8;
    return (int32_t)(int16_t)(((int32_t)distance * 256) / ticks) * 256;
}
/* ROM 0x4F0BC: walks to the x of the step (work_1); Powhatan is told how long it still takes */
static void walk_arrive_state(Object *self, Object **link, OwnerState *o) {
    int16_t distance = (int16_t)(gs.actor_origin_x - (int16_t)o->work_1);
    int32_t speed = o->vel_x < 0 ? -o->vel_x : o->vel_x, target; uint16_t frames_left;
    (void)self; (void)link;
    if (!(o->base_attr & 0x800)) distance = (int16_t)-distance;
    if (distance <= 0) { gs.powhatan_gesture = 0; o->events |= EV(0, 0); return; }
    target = stride_speed(distance, speed, &frames_left);
    gs.powhatan_gesture = frames_left;
    if (target < 0x18000 || target > 0x28000) target = 0x20000;
    owner_approach(o, &o->vel_x, target, 0x3000, 1);
    walk_move(o);
}

static void pause_ctrl(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x61ABE, 0x61B20 */
    (void)link; if (o->events & EV(1, 3)) next_step(self, o);
}
static void pause_init(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x61ACE: the step gives the length */
    Object *timer;
    (void)link; o->events &= ~(uint32_t)EV(1, 3);
    timer = container_spawn_in_list_a(self, TPL_PAUSE_TIMER, o);
    if (timer) timer->data.timer_trigger.timer = (int32_t)(((uint32_t)o->work_0 << 16) | o->work_1);
}
static void message_wait_init(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x61B30 */
    (void)self; (void)link; o->events &= ~(uint32_t)EV(1, 3);
}
static void message_wait_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x61B3C */
    (void)self; (void)link; if (text_message_ended()) o->events |= EV(1, 3);
}
static void fade_wait_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x61B7E */
    (void)link; if (o->events & EV(1, 5)) next_step(self, o);
}
static void fade_wait_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x61B8E */
    (void)self; (void)link; o->events &= ~(uint32_t)EV(1, 5);
}
static void fade_wait_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x61B96 */
    (void)self; (void)link; if (fade_finished(FADE_TO_BLACK)) o->events |= EV(1, 5);
}
/* ROM 0x61BBE: the level is over */
static void level_end_init(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    if (gs.meeko_items_count >= MEEKO_BONUS_ITEMS) {
        gs.password_level = 1;
        gs.continuation_fn = state_level2_intro;
        state_request(state_meeko_bonus);
    } else state_request(state_level2_intro);
}

/* ROM 0x61F60 (contact routine of the twig pile group 0x61EEC): whoever touches it gets event (0, 5) and is turned to face left */
static void twig_contact(OwnerState *self, OwnerState *other) {
    (void)self;
    other->events |= OWNER_EVENT_BYTE_BIT(0, 5);
    other->base_attr |= OWNER_HFLIP;
}

void objscripts_register_level1_events(void) {
    hit_response_register(0x61F60, twig_contact);
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x449CA, block_surface_init }, { 0x56558, glide_spot_state }, { 0x5697C, gap_spot_state },
        { 0x61826, scene_wait_init }, { 0x61830, scene_wait_state }, { 0x618A4, scene_load_init }, { 0x618EE, scene_load_state },
        { 0x61948, powhatan_init }, { 0x6199A, powhatan_state }, { 0x61F2E, twig_init },
        { 0x4ED3A, scripted_init }, { 0x4ED38, walk_idle }, { 0x4ED86, first_step_ctrl }, { 0x4ED92, walk_idle },
        { 0x4F006, walk_start_ctrl }, { 0x4F022, walk_start_init }, { 0x4F044, walk_start_state },
        { 0x4F08C, walk_arrive_ctrl }, { 0x4F098, walk_arrive_init }, { 0x4F0BC, walk_arrive_state },
        { 0x61ABE, pause_ctrl }, { 0x61ACE, pause_init }, { 0x61B20, pause_ctrl }, { 0x61B30, message_wait_init }, { 0x61B3C, message_wait_state },
        { 0x61B7E, fade_wait_ctrl }, { 0x61B8E, fade_wait_init }, { 0x61B96, fade_wait_state }, { 0x61BBC, walk_idle }, { 0x61BBE, level_end_init },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
