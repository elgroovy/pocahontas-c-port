/* The "streak" sequences of the player (ROM 0x380DE .. 0x39A32): what happens when Pocahontas touches one of the helper objects of the level
 * (its code sets player.helper_kind to the kind, player.touched_object to itself and raises event bit (1, 4) of the player).
 *   - 0x380DE (streak_enter) freezes the player, remembers the kind in gs.player_flags and enters the template of the kind (table 0x38116);
 *   - those templates (pose of the player, ctrl/init/state decoded into player_states_data.c) spawn a streak group at the object (a world_spawn group
 *     whose child, template 0x38214, loads the graphics of the helper animal from the table at 0x3813E, then enters the animal's streamed-sprite
 *     template) and wait for the animations to raise their events;
 *   - the animal's template (0x38358, 0x38664, ...) keeps the object at its place until the streak sprite reaches the frame that lets it fly to the
 *     player; template 0x3801A (the last one) frees the graphics, raises event (1, 5) of the player (it goes on with its pose 0x39FA2) and ends the group.
 * The tails below are the parts of those templates that the generator does not decode. Names: player_streak_*. */
#include "player/player.h"
#include "assets/bhc3_blocks.h"
#include "camera/camera_follow.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_KIND_TEMPLATES = 0x38116, ROM_KIND_GRAPHICS = 0x3813E, GRAPHICS_ENTRY_BYTES = 8,      /* table 0x38116: template per kind; 0x3813E: {BHC3 block, template of the animal} per kind */
    EV_BLOCK_LOADED = 0x80000000u, EV_STREAK_DONE = EV(1, 2), EV_SEQUENCE_PLAYS = 0x200000, EV_RETURN_TO_IDLE = EV(1, 5), EV_NEXT_STEP = EV(1, 6),
    EV_TOUCHED_FLEW = 0x40000, STATE_PICKUP_TARGET = 7,
    SOUND_STREAK = 0x29, CULL_NEVER = 0x80,
    GROUP_GLIDE_EFFECT = 0x3EE98, SPRITE_HAIR_STREAK = 0x380A8
};

/* ---- shared pieces ---- */

/* field of the helper kind's graphics table */
static uint32_t graphics_entry(unsigned field) { return ROM_KIND_GRAPHICS + (uint32_t)player.helper_kind * GRAPHICS_ENTRY_BYTES + field; }
/* the graphics block of the collected kind */
static uint32_t kind_graphics_block(void) { return rom32(graphics_entry(0)); }

/* ROM 0x380BE */
static void streak_end_sound(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    audio_sound_stop(SOUND_STREAK);
    audio_track_play(gs.music_track);
    gs.group_kill_request = 0xFF;                                   /* objscript_group_end */
}

/* ROM 0x384CA, 0x38A1A, 0x38DF6, 0x3970A, 0x39AA4: the player may be controlled again */
static void streak_unlock(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->input_locked = 0; }

/* ROM 0x397D2: the music of the level starts again */
static void streak_music_restart(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    audio_stop_all();
    audio_track_play(gs.music_track);
}

/* ROM 0x38264: the graphics of the animal have been decoded: sound, then the animal's own template */
static void streak_graphics_ready(Object *self, Object **link, OwnerState *o) {
    (void)link;
    audio_stop_all();
    if (gs.sfx_enabled) audio_effect_play(SOUND_STREAK);
    container_enter_template(self, rom32(graphics_entry(4)), o);
}

/* ROM 0x380DE: the kind of helper in player.helper_kind starts its sequence */
static void streak_enter(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->state_id = 0;
    o->events &= 0x8000;
    player.switch_lock++;                                             /* no switching of characters meanwhile */
    gs.player_flags |= 1u << (player.helper_kind & 31);               /* this kind was collected */
    container_enter_template(self, rom32(ROM_KIND_TEMPLATES + (uint32_t)player.helper_kind * 4), o);
}

/* A streak group (world_spawn) is created at the touched object plus an offset; its actor then flies to the player in `frames` steps:
 * velocity = ((target - origin) >> 8) / frames << 8, the divide being a signed 16 bit divs (the low word of the dividend is kept on overflow). */
typedef struct StreakGroup {
    uint32_t group; int32_t dx, dy;      /* offset of the start from the touched object (16.16; dy is subtracted) */
    int flip;                            /* -1 keep, 0 clear, 1 set the horizontal flip of the copied attribute */
    int16_t frames; int32_t target_dy;   /* extra added to the target y */
    int anchor_target;                   /* the target is the player's position in the world (anchor added), like ROM 0x38762 */
} StreakGroup;

/* per frame step over the remaining frames */
static int32_t streak_step(int32_t distance_16_16, int16_t frames) {
    int32_t d = distance_16_16 >> 8, q = d / frames;
    if (q < -32768 || q > 32767) q = d;
    return (int32_t)(int16_t)q * 256;
}

/* spawns a streak flying from the helper to Pocahontas */
static void streak_spawn(const StreakGroup *s) {
    OwnerState *src = player.touched_object, *me = player.object, *a;
    Object *g = world_spawn(s->group);
    uint16_t attr = src->base_attr;
    int32_t tx = me->x, ty = me->y;
    if (!g) return;
    a = g->data.container.actor;
    if (s->flip == 0) attr &= (uint16_t)~OWNER_HFLIP; else if (s->flip == 1) attr |= OWNER_HFLIP;
    a->x = src->x + s->dx; a->y = src->y - s->dy; a->base_attr = attr;
    if (s->anchor_target) {
        tx = (int32_t)(((uint32_t)(uint16_t)((int16_t)(me->x >> 16) + me->anchor->x) << 16) | ((uint32_t)me->x & 0xFFFF));
        ty = (int32_t)(((uint32_t)(uint16_t)((int16_t)(me->y >> 16) + me->anchor->y) << 16) | ((uint32_t)me->y & 0xFFFF));
    }
    a->vel_x = streak_step(tx - a->x, s->frames);
    a->vel_y = streak_step(ty - 0x1C0000 - a->y + s->target_dy, s->frames);
}

static const StreakGroup STREAK_382A4 = { 0x38330,  0x500000, 0x100000, -1, 0x26, 0, 0 };
static const StreakGroup STREAK_38762 = { 0x38800, -0x410000, 0x180000, -1, 0x18, 0, 1 };
static const StreakGroup STREAK_38A20 = { 0x38AB0,  0x460000, 0x100000,  0, 0x26, 0, 0 };
static const StreakGroup STREAK_38DFC = { 0x38E88, -0x5A0000, 0x100000, -1, 0x1F, 0, 0 };
static const StreakGroup STREAK_391C8 = { 0x39254, -0x4A0000, 0x200000, -1, 0x18, 0, 0 };
static const StreakGroup STREAK_394DA = { 0x3956A, -0x3A0000, 0x200000,  1, 0x1E, 0, 0 };
static const StreakGroup STREAK_397F2 = { 0x3987A,  0x5A0000, 0x200000, -1, 0x18, 0, 0 };

/* ROM 0x3EE68: the glide / streak effect group appears at the actor's position */
void player_effect_spawn_at(OwnerState *o) {
    Object *g = world_spawn(GROUP_GLIDE_EFFECT);
    if (!g) return;
    g->data.container.actor->x = o->x; g->data.container.actor->y = o->y;
}

/* ---- tails of the generated templates ---- */

/* the animal's template (0x38358 ...): init keeps the actor alive off screen; state moves it once the streak sprite has passed `frame` */
static void streamed_init_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->cull_flags = CULL_NEVER; }
static void streamed_state_after(OwnerState *o, int16_t frame) {
    if ((int16_t)player.pose_sprite->data.sprite_actor.frame_request > frame) { o->x += o->vel_x; o->y += o->vel_y; }
}
/* ROM 0x38F26 / 0x39608: streamed helper state, variant ending after step 7 */
static void streamed_state_7(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; streamed_state_after(o, 7); }
/* ROM 0x38F26 / 0x39608: streamed helper state, variant ending after step 6 */
static void streamed_state_6(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; streamed_state_after(o, 6); }

/* ROM 0x38238 (template 0x38214, init): the block of the animal is decoded in the background; its completion raises event bit 31 */
static void group_child_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->events &= ~EV_BLOCK_LOADED;
    o->cull_flags = CULL_NEVER;
    bhc3_block_load(kind_graphics_block());
    o->events |= EV_BLOCK_LOADED;
}

/* ROM 0x38060 (template 0x3801A, init): the animal arrives; its graphics are freed and the player is told */
static void last_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    player.object->events |= EV_SEQUENCE_PLAYS;
    o->events &= ~EV_STREAK_DONE;
    bhc3_block_free(kind_graphics_block());
    container_spawn_in_list_a(self, SPRITE_HAIR_STREAK, o);
}

/* ROM 0x38712 / 0x3871A (template 0x386FA, the end of kind 2): the group ends; the graphics are freed, the kind counts as collected, the music resumes */
static void end_group_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; gs.group_kill_request = 0xFF; }
static void finish_kind_init_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link; (void)o;
    bhc3_block_free(kind_graphics_block());
    gs.player_flags |= 4;
    gs.pause_requested = 1;
    audio_stop_all();
    audio_track_play(gs.music_track);
}

/* ROM 0x381F8 (template 0x3818E, state): the pose of the player reached its frame 1 */
static void return_state_tail(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (player.pose_sprite->data.sprite_actor.frame_request == 1) { o->events |= EV_RETURN_TO_IDLE; gs.pause_requested = 1; }
}

/* ROM 0x38C6A / 0x39066: the touched object is in its state 7 */
static void next_step_if_target_state_7(Object *self, Object **link, OwnerState *o) {
    OwnerState *t = player.touched_object;
    (void)self; (void)link;
    if (t && t->state_id == STATE_PICKUP_TARGET) o->events |= EV_NEXT_STEP;
}
/* ROM 0x38CF6 / 0x399B0: the touched object raised its event (1, 2) */
static void next_step_if_touched_flew(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (player.touched_object->events & EV_TOUCHED_FLEW) o->events |= EV_NEXT_STEP;
}
/* ROM 0x3938A */
static void next_step_always(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->events |= EV_NEXT_STEP; }
/* ROM 0x391B8 */
static void return_when_unlocked(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; if (!o->input_locked) o->events |= EV_RETURN_TO_IDLE; }
/* ROM 0x394CE */
static void unlock_and_return(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->input_locked = 0; o->events |= EV_RETURN_TO_IDLE; }

/* pose templates that start a streak: spawn the group, then the pose sprite */
#define STREAK_INIT(fn, streak, sprite) \
    static void fn(Object *self, Object **link, OwnerState *o) { (void)link; streak_spawn(&(streak)); container_spawn_in_list_a(self, (sprite), o); }
STREAK_INIT(init_383EE_tail, STREAK_382A4, 0x38444)
STREAK_INIT(init_3893E_tail, STREAK_38762, 0x38994)
STREAK_INIT(init_38D0E_tail, STREAK_38A20, 0x38D6A)
STREAK_INIT(init_3907C_tail, STREAK_38DFC, 0x390D2)
STREAK_INIT(init_39392_tail, STREAK_391C8, 0x393E8)
STREAK_INIT(init_39628_tail, STREAK_394DA, 0x3967E)
STREAK_INIT(init_399C8_tail, STREAK_397F2, 0x39A1E)

/* ROM 0x38FA0 (template 0x38F46, init): the camera forgets its look-ahead; the pose turns to the other side */
static void init_38F46_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    camera_follow_reset_look();
    if (!(o->base_attr & OWNER_HFLIP)) { o->base_attr |= OWNER_HFLIP; o->events |= EV_NEXT_STEP; }
    else o->base_attr &= (uint16_t)~OWNER_HFLIP;
    container_spawn_in_list_a(self, 0x38FE4, o);
}

/* ROM 0x39756 (template 0x39710, init): an effect at the player, a jingle and a timer that ends the pose */
static void init_39710_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    player_effect_spawn_at(o);
    audio_stop_all();
    if (gs.sfx_enabled) audio_effect_play(SOUND_STREAK);
    container_spawn_in_list_a(self, 0x397C0, o);
    container_spawn_in_list_a(self, 0x397AC, o);
}

/* ROM 0x3EF2E (template 0x3EEC0, state): the effect follows the player and ends when the player has landed */
static void glide_effect_state(Object *self, Object **link, OwnerState *o) {
    OwnerState *p = player.object;
    (void)self; (void)link;
    if ((p->events & 0x1008000) && o->vel_y != 0) o->events |= EV(1, 5);
    o->x = p->x; o->y = p->y;
}

void objscripts_register_player_streaks(void) {
    static const uint32_t init_cull[] = { 0x383B2, 0x386BE, 0x38882, 0x38B32, 0x38F0A, 0x392D6, 0x395EC, 0x398FC };
    static const uint32_t state_7[] = { 0x383CE, 0x386DA, 0x3889E, 0x38B4E, 0x392F2, 0x39918 };
    unsigned i;
    script_register(0x380DE, streak_enter);
    script_register(0x380BE, streak_end_sound);
    script_register(0x38264, streak_graphics_ready);
    script_register(0x384CA, streak_unlock); script_register(0x38A1A, streak_unlock); script_register(0x38DF6, streak_unlock);
    script_register(0x3970A, streak_unlock); script_register(0x39AA4, streak_unlock);
    script_register(0x397D2, streak_music_restart);
    script_register(0x38238, group_child_init_tail);
    script_register(0x38060, last_init_tail);
    script_register(0x381F8, return_state_tail);
    for (i = 0; i < sizeof init_cull / sizeof init_cull[0]; i++) script_register(init_cull[i], streamed_init_tail);
    for (i = 0; i < sizeof state_7 / sizeof state_7[0]; i++) script_register(state_7[i], streamed_state_7);
    script_register(0x38F26, streamed_state_6); script_register(0x39608, streamed_state_6);
    script_register(0x38428, init_383EE_tail); script_register(0x38978, init_3893E_tail); script_register(0x38D4E, init_38D0E_tail);
    script_register(0x390B6, init_3907C_tail); script_register(0x393CC, init_39392_tail); script_register(0x39662, init_39628_tail);
    script_register(0x39A02, init_399C8_tail);
    script_register(0x38FA0, init_38F46_tail);
    script_register(0x39756, init_39710_tail);
    script_register(0x38C6A, next_step_if_target_state_7); script_register(0x39066, next_step_if_target_state_7);
    script_register(0x38CF6, next_step_if_touched_flew); script_register(0x399B0, next_step_if_touched_flew);
    script_register(0x3938A, next_step_always);
    script_register(0x391B8, return_when_unlocked);
    script_register(0x394CE, unlock_and_return);
    script_register(0x3EF2E, glide_effect_state);
    script_register(0x38712, end_group_tail);
    script_register(0x3871A, finish_kind_init_tail);
}
