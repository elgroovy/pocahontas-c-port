/* The player in the water (ROM 0x3CC3A .. 0x3CDE4 dive and swim on the surface of deep water, 0x3FCA0 .. 0x42290 swimming and diving).
 * The templates' controllers are mostly decoded by tools/gen_player_states.py; the parts it cannot express are ported here.
 * Events used: the low word is the pad (0x100 up, 0x200 down, 0x400 left, 0x800 right); byte 3 bit 6 is the A button (stroke harder). */
#include "audio_ctl.h"
#include "collision/ground.h"
#include "collision/slope.h"
#include "collision/slope_query.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/sprite.h"
#include "gfx/sprite_task.h"
#include "gfx/vram.h"
#include "object/object.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "player/player.h"
#include "level/trigger_lines.h"
#include "level/level_hints.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    PAD_UP_BIT = 0x100, PAD_DOWN_BIT = 0x200, PAD_LEFT_BIT = 0x400, PAD_RIGHT_BIT = 0x800,
    EV_WATER_LINE = 1u << 24, EV_WATER_LINES = 0x1800000, EV_ANIM_END = EV(1, 2), EV_STROKE_DONE = EV(1, 5), EV_A_PRESSED = EV(2, 7), EV_HOLDS_LOG = EV(0, 3),
    ABILITY_FAST_SWIM = 4, AIR_NORMAL = 3, AIR_FAST = 2, AIR_HIDDEN = 0xFF,
    SWIM_SPEED = 0xA000, SWIM_SIDE_SPEED = 0x6AAA, SWIM_DRAG = 0x800, SWIM_PUSH = 0x600, SWIM_IDLE_DRAG = 0x300, STROKE_SPEED = 0x1E000,
    SOUND_STROKE = 0x8B, SOUND_SPLASH = 0x2E, SOUND_PLUNGE = 0x25,
    LAYER_SURFACE = 0x94, LAYER_NORMAL = 0x80,
    ANIM_RIPPLE_SURFACE = 0x288D6E, ANIM_RIPPLE_CAMERA_LINE = 0x288DA2, RIPPLE_ATTR = 0x80E0, RIPPLE_LAYER = 0xC8,
    ROM_BUBBLE_TILES = 0x36902, BUBBLE_FRAME_BYTES = 0x80, BUBBLE_FRAMES = 5, BUBBLE_PERIOD = 6, BUBBLE_SIZE = 0x05,
    TRIGGER_TYPE_WATER = 1
};

/* ---- bubbles (ROM 0x3665C player_spawn_effect_with_sound) ---- */

typedef struct Bubble {
    FrameTask task;
    uint16_t vram;
    uint8_t delay, frame;
    int16_t x, y, drift;        /* drift in 8.8 pixels, swings between +-0x100 .. 0x800 */
} Bubble;

/* ROM 0x367C6: transfers the current bubble frame */
static void bubble_upload(const Bubble *b) { dma_queue_add_bytes(DMA_VRAM, b->vram, g_rom + ROM_BUBBLE_TILES + (uint32_t)b->frame * BUBBLE_FRAME_BYTES, BUBBLE_FRAME_BYTES / 2); }

/* ROM 0x366FA frame_task_0366FA: rises 8 pixels and sways every 6 frames, until it leaves the screen or the player leaves the water */
static void bubble_task(FrameTask *t) {
    Bubble *b = (Bubble *)t; int16_t sx, sy, d;
    if (gs.engine_paused) return;
    sx = (int16_t)(b->x - gs.camera_x); sy = (int16_t)(b->y - gs.camera_y);
    if (!player.underwater || gs.player_character_id != 1 || sx < 0 || sx >= 0x150 || sy < 0 || sy > 0x150) { vram_block_free(b->vram); frame_task_unregister(t); return; }
    if (--b->delay == 0) {
        b->delay = BUBBLE_PERIOD;
        b->y = (int16_t)(b->y - 8); sy = (int16_t)(sy - 8);
        d = (int16_t)(b->drift >> 8);
        b->x = (int16_t)(b->x + d); sx = (int16_t)(sx + d);
        if (d < 0) { b->drift = (int16_t)(b->drift + 0x100); if (b->drift >= 0) b->drift = (int16_t)0xFF00; }
        else       { b->drift = (int16_t)(b->drift - 0x100); if (b->drift < 0) b->drift = 0x100; }
        if (++b->frame >= BUBBLE_FRAMES) b->frame = 0;
        bubble_upload(b);
    }
    sprite_entry_append((uint16_t)(sy + 0x70), BUBBLE_SIZE, (uint16_t)((b->vram >> 5) | gs.hud_palette), (uint16_t)(sx + 0x70));
}

/* dx/dy from the player, mirrored by the player's flip bits; frame = first of the five tile frames */
/* ROM 0x3665C: starts an air bubble at an offset from the player */
static void bubble_spawn(const OwnerState *o, int16_t dx, int16_t dy, uint8_t frame) {
    int32_t v; uint8_t sound; Bubble *b;
    if (gs.player_character_id != 1) return;
    if (!(o->base_attr & OWNER_HFLIP)) dx = (int16_t)-dx;
    if (o->base_attr & 0x1000) dy = (int16_t)-dy;
    v = vram_block_alloc(0x80);
    if (v == VRAM_NONE) return;
    sound = (uint8_t)(random_below(2) + 0x2F);
    if (gs.sfx_enabled) audio_effect_play(sound);
    b = (Bubble *)frame_task_register(sizeof *b, 0x8000, bubble_task);
    if (!b) { vram_block_free((uint16_t)v); return; }
    b->vram = (uint16_t)v;
    b->x = (int16_t)(dx + gs.actor_origin_x); b->y = (int16_t)(dy + gs.actor_origin_y);
    b->drift = (int16_t)((o->base_attr & OWNER_HFLIP) ? 0x0800 : 0xF800);
    b->delay = 1; b->frame = frame;
}

/* ---- entering and leaving the water ---- */

/* fades the player palette to a set */
static void water_tint(unsigned slot) {
    uint32_t set = palette_slot_copy(1, slot);                             /* the player's palette slot now names the other set */
    if (gs.player_character_id == 1 && (int16_t)gs.hud_palette >= 0)
        fade_start_held(FADE_TO_SHADOW, g_rom + set + 2, (unsigned)(gs.hud_palette >> 8) + 2, 0xF, 3, 0xF);
}
static void water_enter(void) { player.underwater = 0xFF; water_tint(2); }     /* ROM 0x42292 */
static void water_leave(void) { player.underwater = 0; water_tint(4); }        /* ROM 0x422C6 */

/* a sprite that stays at the water line and follows the player sideways (ROM 0x3FF00 / 0x3FF24): it stops looping, and so ends, once they leave */
static void ripple_surface_update(SpriteTask *s) {
    OwnerState *p = player.object;
    if (p->state_id != 0x0D && p->state_id != 0x1A) s->sa.event_bit &= (uint8_t)~SPRITE_TASK_LOOP;
    s->x = (int16_t)(p->x >> 16);
}
/* ROM 0x3FF24: per frame callback of the ripple at a water line */
static void ripple_line_update(SpriteTask *s) {
    if (!player.trigger_line) s->sa.event_bit &= (uint8_t)~SPRITE_TASK_LOOP;
    s->x = (int16_t)(player.object->x >> 16);
}
/* a ripple sprite at the water line */
static void ripple_spawn(const OwnerState *o, uint32_t anim, void (*update)(SpriteTask *)) {
    SpriteTask *s;
    if (!player.trigger_line) return;
    s = sprite_task_spawn(anim, (int16_t)(o->x >> 16), (int16_t)trigger_lines_u16(player.trigger_line + 2), RIPPLE_ATTR, RIPPLE_LAYER);
    if (s) s->update = update;
}

/* ROM 0x3FCA0: the player crosses a water line of type 4 */
void player_water_line_effect(OwnerState *o) {
    ripple_spawn(o, ANIM_RIPPLE_CAMERA_LINE, ripple_line_update);
    if (gs.sfx_enabled) audio_effect_play(SOUND_PLUNGE);
}

/* ROM 0x3FE62: falls into deep water and starts swimming at the surface */
static void water_fall_in(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->vel_x = (o->base_attr & OWNER_HFLIP) ? -0x14000 : 0x14000;
    o->vel_y = 0x50000;
    o->layer = LAYER_SURFACE;
    o->events = 0;
    if (player.trigger_line) effect_splash_spawn((int16_t)(o->x >> 16), (int16_t)trigger_lines_u16(player.trigger_line + 2));
    ripple_spawn(o, ANIM_RIPPLE_SURFACE, ripple_surface_update);
    if (gs.sfx_enabled) audio_effect_play(SOUND_PLUNGE);
    container_enter_template(self, (o->base_attr & OWNER_HFLIP) ? 0x400AE : 0x3FF3C, o);
}

/* ---- shared helpers ---- */

/* ROM 0x3FCE6: keeps the player just under the water line while they swim along it */
static void snap_below_line(OwnerState *o) {
    player.trigger_line = player_trigger_line_find(o, 0x18, 0x23);
    o->events &= ~(uint32_t)EV(1, 7);
    if (!player.trigger_line) return;
    o->y = (int32_t)((uint32_t)(uint16_t)(trigger_lines_u16(player.trigger_line + 2) + 0x23) << 16);
    o->vel_y = 0;
    o->events |= EV(1, 7);
}
/* ROM 0x375AC: moves with the water current added */
static void move_with_current(OwnerState *o) {
    int32_t vx = o->vel_x, vy = o->vel_y;
    o->vel_x = vx + player.ambient_vel_x; o->vel_y = vy + player.ambient_vel_y;
    collision_move_actor(o, -16, -32, 16, 0);
    o->vel_x = vx; o->vel_y = vy;
}
/* math_approach_value_long as every swimming state calls it: with the fast swim ability and A held it is twice as quick (and air is shown as 2) */
/* speed toward the pad direction, faster with the fast stroke */
static void swim_approach(OwnerState *o, int vertical, int32_t target, int32_t step) {
    player.health = AIR_NORMAL;
    if ((gs.player_flags & ABILITY_FAST_SWIM) && player.fast_stroke) { player.health = AIR_FAST; target *= 2; step *= 2; }
    owner_approach(o, vertical ? &o->vel_y : &o->vel_x, target, step, !vertical);
}
static void release_log(OwnerState *o) {                                       /* ROM 0x3FD26 */
    if (!(o->events & EV_HOLDS_LOG)) return;
    o->events &= ~(uint32_t)EV_HOLDS_LOG;
    if (player.touched_log) player.touched_log->events &= ~4u;
}
/* horizontal speed in the facing direction */
static void set_vel_x(OwnerState *o, int32_t v) { o->vel_x = (o->base_attr & OWNER_HFLIP) ? -v : v; }
/* clears the flips */
static void face_right(OwnerState *o) { o->base_attr &= (uint16_t)~0x1800; }
/* faces left */
static void face_left(OwnerState *o) { o->base_attr = (uint16_t)((o->base_attr | OWNER_HFLIP) & ~0x1000); }
/* spawns a sprite template */
static void sprite(Object *self, OwnerState *o, uint32_t tpl) { container_spawn_in_list_a(self, tpl, o); }
/* spawns the sprite and remembers it (-0x6D06) */
static void pose_sprite(Object *self, OwnerState *o, uint32_t tpl) { player.pose_sprite = container_spawn_in_list_a(self, tpl, o); }
/* requested frame of the remembered sprite */
static uint16_t pose_frame(void) { return player.pose_sprite ? player.pose_sprite->data.sprite_actor.frame_request : 0xFFFF; }

/* bubbles the strokes release: {animation frame, dx, dy, first tile frame} */
typedef struct Burst { uint8_t frame; int8_t dx, dy; uint8_t first; } Burst;
/* bubbles on the listed animation frames */
static void bursts(const OwnerState *o, const Burst *b, unsigned n) {
    unsigned i;
    for (i = 0; i < n; i++) if (o->frame_flags == b[i].frame) bubble_spawn(o, b[i].dx, b[i].dy, b[i].first);
}
#define BURSTS(o, a) bursts(o, a, sizeof a / sizeof a[0])
static const Burst BURSTS_SIDE_IDLE[]   = { {3, 0x0B, 0x0E, 0}, {6, 0x19, -14, 0}, {6, 0x19, -14, 2}, {0x0B, 0x1C, -4, 0}, {0x0D, 0x28, 0, 0} };
static const Burst BURSTS_SIDE_SWIM[]   = { {4, 0x22, -4, 0}, {4, 0x22, -4, 2}, {5, 3, 4, 0}, {0x0E, 0x20, 0, 0} };
static const Burst BURSTS_SIDE_SWIM_B[] = { {4, 0x22, -4, 0}, {5, 3, 4, 0}, {0x0E, 0x20, 0, 0} };
static const Burst BURSTS_UP_IDLE[]     = { {3, 0x11, -20, 0}, {4, 0x1B, 0x0F, 0} };
static const Burst BURSTS_DOWN_IDLE[]   = { {4, 0x18, 0x0E, 0}, {5, 0x13, -16, 0} };
static const Burst BURSTS_VERTICAL[]    = { {3, 0, 0x0B, 0}, {5, 3, 0x2F, 0}, {5, 3, 0x2F, 2} };
static const Burst BURSTS_TURN[]        = { {7, 0x1D, 0x0E, 0} };
static const Burst BURSTS_SURFACE[]     = { {7, 7, 0x0A, 0}, {0x0C, 0x22, -6, 0} };

/* consumes the A press */
static void clear_a(OwnerState *o) { o->events &= ~(uint32_t)EV_A_PRESSED; }

/* ---- dive from a ledge or a jump into deep water, and floating on it (templates 0x3CC3A, 0x3CD3C) ---- */

static void dive_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x3CCA4 */
    (void)self; (void)link;
    if (o->events & EV_WATER_LINE) {
        owner_approach(o, &o->vel_y, 0x1C000, 0x5555, 0);
        if (o->vel_y == 0x1C000) o->events |= EV_STROKE_DONE;
    } else {
        player_trigger_probe(o);
        owner_approach(o, &o->vel_y, 0x70000, 0xAAA, 0);
        if ((o->events & EV_WATER_LINE) && player.trigger_line) {
            effect_splash_spawn((int16_t)(o->x >> 16), (int16_t)trigger_lines_u16(player.trigger_line + 2));
            if (gs.sfx_enabled) audio_effect_play(SOUND_SPLASH);
            water_enter();
            gs.player_character_id = 1;
        }
    }
    player_move_standing(o);
}
static void float_state(Object *self, Object **link, OwnerState *o) {        /* ROM 0x3CDE4 */
    (void)self; (void)link;
    BURSTS(o, BURSTS_SURFACE);
    gs.player_character_id = 1;
    player_move_standing(o);
}
static void float_stroke(Object *self, Object **link, OwnerState *o) {       /* ROM 0x3CE36 */
    (void)self; (void)link; (void)o;
    if (gs.level_number != 4) player.switch_lock--;
}

/* ---- swimming at the surface (templates 0x3FF3C facing right, 0x400AE facing left and their turns) ---- */

/* ROM 0x3FDE4: climbs out onto the bank: places the player where the climbing animation started and stands them on the ground found there */
static void surface_climb_out(Object *self, Object **link, OwnerState *o) {
    SlopeBest best; int16_t x, y;
    (void)self; (void)link;
    x = (int16_t)((int16_t)(player.saved_position >> 16) + ((o->base_attr & OWNER_HFLIP) ? -5 : 5));
    y = (int16_t)player.saved_position;
    o->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)o->y & 0xFFFF));
    slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, (int16_t)(y - 0x28), 1, 0x50);
    if (!best.seg) return;
    collision_actor_stand_on_slope(o, best.seg, (int16_t)(x - slope_i16(best.seg, SLOPE_X0)));
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x);
    gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}
static void climb_out_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x3FD8E */
    (void)link;
    o->layer = LAYER_NORMAL;
    set_vel_x(o, 0); o->vel_y = 0;
    player.trigger_line = 0;
    sprite(self, o, 0x3FDCA);
}
/* DOWN with the diving ability, on a water line: dive */
static void surface_ctrl(Object *self, Object **link, OwnerState *o) {       /* ROM 0x3FFA4 / 0x40116 */
    (void)link;
    if (player.trigger_line && trigger_lines_u16(player.trigger_line + 6) == TRIGGER_TYPE_WATER && (gs.player_flags & 8) && (o->events & PAD_DOWN_BIT)) {
        o->initial_frame = 0;
        container_enter_template(self, 0x40384, o);
    }
}
static void surface_right_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); pose_sprite(self, o, 0x40004); }   /* ROM 0x3FFE2 */
static void surface_left_init(Object *self, Object **link, OwnerState *o) {  /* ROM 0x40154 */
    (void)link;
    face_right(o); o->base_attr |= OWNER_HFLIP;
    pose_sprite(self, o, 0x4017C);
}
/* shared by the surface swim states: speed, ledge checks, stays under the line */
static void surface_swim(OwnerState *o, unsigned pad_bit) {
    owner_approach(o, &o->vel_x, (o->events & pad_bit) ? SWIM_SPEED : 0, SWIM_DRAG, 1);
    player_ledge_check(o, 0x4007E);                                          /* the two ledge tables hold the same entries */
    snap_below_line(o);
    player_move_standing(o);
    clear_a(o);
}
static void surface_right_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; surface_swim(o, PAD_RIGHT_BIT); }   /* ROM 0x4002C */
static void surface_left_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; surface_swim(o, PAD_LEFT_BIT); }     /* ROM 0x401A4 */
static void surface_stop_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); release_log(o); sprite(self, o, 0x40288); }  /* ROM 0x40266 */
static void surface_stop_left_init(Object *self, Object **link, OwnerState *o) { (void)link; face_left(o); release_log(o); sprite(self, o, 0x4033A); }  /* ROM 0x40312 */
static void surface_drift_state(Object *self, Object **link, OwnerState *o) {   /* ROM 0x402C0 / 0x40372 */
    (void)self; (void)link;
    snap_below_line(o);
    player_move_standing(o);
    clear_a(o);
}
static void surface_dive_init(Object *self, Object **link, OwnerState *o) {  /* ROM 0x403E0 */
    (void)link;
    o->layer = LAYER_NORMAL;
    face_right(o);
    set_vel_x(o, 0); o->vel_y = 0;
    release_log(o);
    water_enter();
    player.trigger_line = 0;
    gs.camera_target_y = (int16_t)player.camera_offset_y;
    player.fast_stroke = 0;
    sprite(self, o, 0x40448);
    player.health = AIR_NORMAL;
}
static void surface_dive_anim(Object *self, Object **link, OwnerState *o) {  /* ROM 0x4039C */
    (void)link;
    if (o->events & EV_ANIM_END) player_enter_by_pose_frame(self, o, 0x4046A, 0x41D70);
}
static void move_and_clear_a(Object *self, Object **link, OwnerState *o) {   /* ROM 0x4045C / 0x40522 */
    (void)self; (void)link;
    player_move_standing(o);
    clear_a(o);
}
static void surface_return_ripple(Object *self, Object **link, OwnerState *o) {   /* ROM 0x40530 */
    (void)self; (void)link;
    o->layer = LAYER_SURFACE;
    ripple_spawn(o, ANIM_RIPPLE_SURFACE, ripple_surface_update);
}
static void surfacing_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x404C4 */
    (void)link;
    face_right(o);
    set_vel_x(o, 0); o->vel_y = 0;
    water_leave();
    sprite(self, o, 0x4050E);
    player.health = AIR_HIDDEN;
}
/* pushing a floating log from the water (state 0x1A) */
static void log_grab_init(Object *self, Object **link, OwnerState *o) {      /* ROM 0x4059E */
    (void)link;
    if (gs.level_number == 1) {
        gs.hints[HINT_FIRST_CLIMB].done = 0xFF;
        if (!gs.hints[HINT_WATER].frames && !gs.hints[HINT_WATER].done) gs.hints[HINT_WATER].frames = 0xE10;
    }
    o->events &= ~(uint32_t)EV(1, 2);
    face_right(o);
    set_vel_x(o, 0); o->vel_y = 0;
    sprite(self, o, 0x405FA);
}
static void log_push_right_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); sprite(self, o, 0x4066E); }   /* ROM 0x40650 */
static void log_push_left_init(Object *self, Object **link, OwnerState *o) {  /* ROM 0x40828 */
    (void)link;
    face_left(o); sprite(self, o, 0x4084C);
}
/* shared by swimming against a log: the log takes the player's speed */
static void log_push(OwnerState *o, unsigned pad_bit) {
    if (player.touched_log) player.touched_log->vel_x = o->vel_x;
    owner_approach(o, &o->vel_x, (o->events & pad_bit) ? -SWIM_SPEED : 0, SWIM_DRAG, 1);
    player_move_standing(o);
}
static void log_push_right_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; log_push(o, PAD_LEFT_BIT); }   /* ROM 0x40682 */
static void log_push_left_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; log_push(o, PAD_RIGHT_BIT); }   /* ROM 0x40860 */
static void log_let_go_right_init(Object *self, Object **link, OwnerState *o) {   /* ROM 0x40706 */
    (void)link;
    face_right(o); set_vel_x(o, 0); release_log(o); sprite(self, o, 0x4073A);
}
static void log_turn_init(Object *self, Object **link, OwnerState *o) {      /* ROM 0x40794 */
    (void)link;
    face_left(o); set_vel_x(o, 0); o->vel_y = 0; sprite(self, o, 0x407D2);
}
static void log_let_go_left_init(Object *self, Object **link, OwnerState *o) {    /* ROM 0x408E0 */
    (void)link;
    face_left(o); set_vel_x(o, 0); release_log(o); sprite(self, o, 0x4091A);
}

/* ---- under water (state 0x11): idle poses, strokes and turns ---- */

static void stroke_flag(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; player.fast_stroke = 1; }   /* ROM 0x41032 0x4157E 0x41AAA 0x4200C */
static void stop_x(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; set_vel_x(o, 0); }                      /* ROM 0x40E1A 0x418B6 */
static void kick_forward(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; set_vel_x(o, STROKE_SPEED); }     /* ROM 0x40B18 0x40D0E 0x42138 0x4227A */
static void kick_back(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; set_vel_x(o, -STROKE_SPEED); }       /* ROM 0x4168C 0x417A4 */

/* ROM 0x4117A / 0x41BF8: at the end of an upward stroke: above the surface line the player is pushed back under it */
static void check_surface(Object *self, Object **link, OwnerState *o) {
    int32_t vy = o->vel_y;
    (void)self; (void)link;
    o->vel_y = (int32_t)(((uint32_t)o->vel_y & 0xFFFF) | 0xFFE70000u);
    player.trigger_line = player_trigger_line_find(o, 0x18, 0x23);
    o->vel_y = (int32_t)(((uint32_t)o->vel_y & 0xFFFF) | ((uint32_t)vy & 0xFFFF0000u));
    if (!(o->events & EV_WATER_LINES)) { player_probe_move(o, 0, -13); player_probe_move(o, 0, -12); }
    o->events &= ~(uint32_t)EV_WATER_LINES;
}
static void probe_down(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; player_probe_move(o, 0, 13); player_probe_move(o, 0, 12); }   /* ROM 0x412D6 0x41D5A */

/* the animation chooses the stroke that follows */
static void turn_into_swim_left(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_ANIM_END) player_enter_by_pose_frame(self, o, 0x40B0A, 0x417BC); }  /* ROM 0x40958 */
static void turn_into_swim_right(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_ANIM_END) player_enter_by_pose_frame(self, o, 0x40D00, 0x40D26); }  /* ROM 0x40B54 */
static void turn_into_swim_up_facing_right(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_ANIM_END) player_enter_by_pose_frame(self, o, 0x41170, 0x412EC); }  /* ROM 0x4105E */
static void turn_into_swim_up_facing_left(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV_ANIM_END) player_enter_by_pose_frame(self, o, 0x41BEE, 0x412EC); }  /* ROM 0x41AD6 */

static void idle_side_right_init(Object *self, Object **link, OwnerState *o) { (void)link; face_left(o); player.fast_stroke = 0; sprite(self, o, 0x409C4); }  /* ROM 0x4099C */
static void idle_side_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); player.fast_stroke = 0; sprite(self, o, 0x40BBA); }       /* ROM 0x40B98 */
static void idle_side_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x409D8 / 0x40BCE */
    (void)self; (void)link;
    swim_approach(o, 0, 0, SWIM_DRAG);
    swim_approach(o, 1, 0, SWIM_DRAG);
    snap_below_line(o);
    BURSTS(o, BURSTS_SIDE_IDLE);
    move_with_current(o);
    clear_a(o);
}

static void swim_right_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); pose_sprite(self, o, 0x40E06); }   /* ROM 0x40DE4 */
/* a sideways stroke: the glide of the animation's frame 13 either ends it (no direction held, full speed) or kicks again */
/* shared by the sideways underwater stroke states */
static void swim_side_state(Object *self, Object **link, OwnerState *o, unsigned dir_bit, int32_t end_speed, const Burst *b, unsigned nb) {
    int ended = 0;
    (void)self; (void)link;
    o->events &= ~(uint32_t)EV_STROKE_DONE;
    if (pose_frame() == 0x0D) {
        if (!(o->events & dir_bit)) {
            if (o->vel_x == end_speed) { o->events |= EV_STROKE_DONE; ended = 1; }
        } else {
            set_vel_x(o, STROKE_SPEED);
            if (gs.sfx_enabled) audio_effect_play(SOUND_STROKE);
        }
    }
    if (!ended) {
        swim_approach(o, 0, SWIM_SPEED, SWIM_PUSH);
        if (o->events & PAD_DOWN_BIT)    swim_approach(o, 1, SWIM_SIDE_SPEED, SWIM_DRAG);
        else if (o->events & PAD_UP_BIT) swim_approach(o, 1, -SWIM_SIDE_SPEED, SWIM_DRAG);
        else                             swim_approach(o, 1, 0, SWIM_IDLE_DRAG);
    }
    snap_below_line(o);
    bursts(o, b, nb);
    move_with_current(o);
}
static void swim_right_state(Object *self, Object **link, OwnerState *o) { swim_side_state(self, link, o, PAD_RIGHT_BIT, SWIM_SPEED, BURSTS_SIDE_SWIM, 4); }    /* ROM 0x40E2E */
static void swim_left_state(Object *self, Object **link, OwnerState *o) { swim_side_state(self, link, o, PAD_LEFT_BIT, -SWIM_SPEED, BURSTS_SIDE_SWIM_B, 3); }   /* ROM 0x418CA */

static void idle_up_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); o->vel_y = 0; player.fast_stroke = 0; sprite(self, o, 0x410CC); }   /* ROM 0x410A2 */
static void idle_up_left_init(Object *self, Object **link, OwnerState *o) { (void)link; player.fast_stroke = 0; sprite(self, o, 0x41B4A); }                          /* ROM 0x41B2E */
static void idle_up_state(Object *self, Object **link, OwnerState *o) {       /* ROM 0x410E0 / 0x41B5E */
    (void)self; (void)link;
    swim_approach(o, 0, 0, SWIM_DRAG);
    snap_below_line(o);
    BURSTS(o, BURSTS_UP_IDLE);
    move_with_current(o);
    clear_a(o);
}
static void idle_down_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); o->vel_y = 0; player.fast_stroke = 0; sprite(self, o, 0x41236); }   /* ROM 0x4120C */
static void idle_down_left_init(Object *self, Object **link, OwnerState *o) { (void)link; player.fast_stroke = 0; sprite(self, o, 0x41CBA); }                          /* ROM 0x41C9E */
static void idle_down_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x4124A / 0x41CCE */
    (void)self; (void)link;
    swim_approach(o, 0, 0, SWIM_DRAG);
    BURSTS(o, BURSTS_DOWN_IDLE);
    move_with_current(o);
    clear_a(o);
}

static void swim_up_init(Object *self, Object **link, OwnerState *o) {        /* ROM 0x41386: upward strokes are the downward ones flipped vertically */
    (void)link;
    o->base_attr = (uint16_t)((o->base_attr & ~OWNER_HFLIP) | 0x1000);
    pose_sprite(self, o, 0x413AE);
}
static void swim_up_state(Object *self, Object **link, OwnerState *o) {       /* ROM 0x413C2 */
    int kick = 1;
    (void)self; (void)link;
    if (pose_frame() == 3) {
        if (o->events & PAD_UP_BIT) {
            o->vel_y = -STROKE_SPEED;
            if (gs.sfx_enabled) audio_effect_play(SOUND_STROKE);
        } else kick = 0;
    }
    if (kick) {
        swim_approach(o, 1, -SWIM_SPEED, SWIM_PUSH);
        if (o->events & PAD_RIGHT_BIT)     swim_approach(o, 0, SWIM_SIDE_SPEED, SWIM_DRAG);
        else if (o->events & PAD_LEFT_BIT) swim_approach(o, 0, -SWIM_SIDE_SPEED, SWIM_DRAG);
        else                               swim_approach(o, 0, 0, SWIM_DRAG);
    }
    snap_below_line(o);
    BURSTS(o, BURSTS_VERTICAL);
    move_with_current(o);
    clear_a(o);
}
static void swim_down_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); pose_sprite(self, o, 0x41E2A); }   /* ROM 0x41E08 */
static void swim_down_state(Object *self, Object **link, OwnerState *o) {     /* ROM 0x41E3E */
    int ended = 0;
    (void)self; (void)link;
    o->events &= ~(uint32_t)EV_STROKE_DONE;
    if (pose_frame() == 3) {
        if (!(o->events & PAD_DOWN_BIT)) {
            if (o->vel_y == SWIM_SPEED) { o->events |= EV_STROKE_DONE; ended = 1; }
        } else {
            o->vel_y = STROKE_SPEED;
            if (gs.sfx_enabled) audio_effect_play(SOUND_STROKE);
        }
    }
    if (!ended) {
        swim_approach(o, 1, SWIM_SPEED, SWIM_PUSH);
        if (o->events & PAD_RIGHT_BIT)     swim_approach(o, 0, SWIM_SIDE_SPEED, SWIM_DRAG);
        else if (o->events & PAD_LEFT_BIT) swim_approach(o, 0, -SWIM_SIDE_SPEED, SWIM_DRAG);
        else                               swim_approach(o, 0, 0, SWIM_DRAG);
    }
    BURSTS(o, BURSTS_VERTICAL);
    move_with_current(o);
}

static void turn_left_init(Object *self, Object **link, OwnerState *o) { (void)link; player.fast_stroke = 0; sprite(self, o, 0x4160C); }   /* ROM 0x415F0 */
static void turn_right_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); set_vel_x(o, 0); player.fast_stroke = 0; sprite(self, o, 0x41724); }  /* ROM 0x416F0 */
static void turn_state(Object *self, Object **link, OwnerState *o) {          /* ROM 0x41620 / 0x41738 */
    (void)self; (void)link;
    swim_approach(o, 1, 0, SWIM_DRAG);
    snap_below_line(o);
    BURSTS(o, BURSTS_TURN);
    move_with_current(o);
    clear_a(o);
}
static void surface_turn_init(Object *self, Object **link, OwnerState *o) { (void)link; face_right(o); set_vel_x(o, 0); player.fast_stroke = 0; sprite(self, o, 0x42094); }  /* ROM 0x42060 */
static void surface_turn_left_init(Object *self, Object **link, OwnerState *o) { (void)link; player.fast_stroke = 0; sprite(self, o, 0x421D6); }                           /* ROM 0x421BA */
static void vertical_turn_state(Object *self, Object **link, OwnerState *o) { /* ROM 0x420A8 / 0x421EA */
    (void)self; (void)link;
    swim_approach(o, 1, 0, SWIM_DRAG);
    snap_below_line(o);
    BURSTS(o, BURSTS_SURFACE);
    move_with_current(o);
    clear_a(o);
}

void objscripts_register_player_water(void) {
    static const struct { uint32_t addr; ScriptFn fn; } scripts[] = {
        { 0x3CCA4, dive_state }, { 0x3CDE4, float_state }, { 0x3CE36, float_stroke }, { 0x3FE62, water_fall_in },
        { 0x3FD8E, climb_out_init }, { 0x3FDE4, surface_climb_out },
        { 0x3FFA4, surface_ctrl }, { 0x40116, surface_ctrl }, { 0x3FFE2, surface_right_init }, { 0x40154, surface_left_init },
        { 0x4002C, surface_right_state }, { 0x401A4, surface_left_state }, { 0x40266, surface_stop_init }, { 0x40312, surface_stop_left_init },
        { 0x402C0, surface_drift_state }, { 0x40372, surface_drift_state },
        { 0x4039C, surface_dive_anim }, { 0x403E0, surface_dive_init }, { 0x4045C, move_and_clear_a },
        { 0x40530, surface_return_ripple }, { 0x404C4, surfacing_init }, { 0x40522, move_and_clear_a },
        { 0x4059E, log_grab_init }, { 0x40650, log_push_right_init }, { 0x40682, log_push_right_state }, { 0x40706, log_let_go_right_init },
        { 0x40794, log_turn_init }, { 0x40828, log_push_left_init }, { 0x40860, log_push_left_state }, { 0x408E0, log_let_go_left_init },
        { 0x40958, turn_into_swim_left }, { 0x40B18, kick_forward }, { 0x4099C, idle_side_right_init }, { 0x409D8, idle_side_state },
        { 0x40B54, turn_into_swim_right }, { 0x40D0E, kick_forward }, { 0x40B98, idle_side_init }, { 0x40BCE, idle_side_state },
        { 0x41032, stroke_flag }, { 0x40E1A, stop_x }, { 0x40DE4, swim_right_init }, { 0x40E2E, swim_right_state },
        { 0x4117A, check_surface }, { 0x4105E, turn_into_swim_up_facing_right }, { 0x410A2, idle_up_init }, { 0x410E0, idle_up_state },
        { 0x412D6, probe_down }, { 0x4120C, idle_down_init }, { 0x4124A, idle_down_state },
        { 0x4157E, stroke_flag }, { 0x41386, swim_up_init }, { 0x413C2, swim_up_state },
        { 0x4168C, kick_back }, { 0x415F0, turn_left_init }, { 0x41620, turn_state }, { 0x417A4, kick_back }, { 0x416F0, turn_right_init }, { 0x41738, turn_state },
        { 0x41AAA, stroke_flag }, { 0x418B6, stop_x }, { 0x418CA, swim_left_state },
        { 0x41BF8, check_surface }, { 0x41AD6, turn_into_swim_up_facing_left }, { 0x41B2E, idle_up_left_init }, { 0x41B5E, idle_up_state },
        { 0x41D5A, probe_down }, { 0x41C9E, idle_down_left_init }, { 0x41CCE, idle_down_state },
        { 0x4200C, stroke_flag }, { 0x41E08, swim_down_init }, { 0x41E3E, swim_down_state },
        { 0x42138, kick_forward }, { 0x42060, surface_turn_init }, { 0x420A8, vertical_turn_state },
        { 0x4227A, kick_forward }, { 0x421BA, surface_turn_left_init }, { 0x421EA, vertical_turn_state },
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
