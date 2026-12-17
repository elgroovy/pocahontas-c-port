/* Meeko's state templates (ROM 0x56F18..0x5AD20) that the generator (tools/gen_player_states.py) could not decode completely: the parts after the
 * decoded prefix, registered under the ROM address of the first instruction they replace. Names: meeko_* */
#include "level/camera_jump.h"
#include "meeko/meeko.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/owner_motion.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "collision/ground.h"
#include "collision/slope.h"
#include "player/player.h"
#include "player/player_states.h"
#include "audio_ctl.h"
#include "text/text.h"
#include "game.h"
#include <stdio.h>

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    EV_ENTER = EV(1, 3), EV_GROUND_BELOW = EV(1, 5), EV_ANIM_ENDED_6 = EV(1, 6), EV_ANIM_ENDED_7 = EV(1, 7), EV_BIT_0_3 = EV(0, 3), EV_BIT_0_5 = EV(0, 5), EV_BIT_0_2 = EV(0, 2),
    EV_ON_GROUND = EV(2, 7), EV_FRAME_A = EV(1, 6), EV_FRAME_B = EV(1, 7), EV_CLIMB_FOUND = EV(0, 0),
    ATTR_HFLIP = 0x800, ATTR_VFLIP = 0x1000, WALK_SPEED = 0x1DC47, GROUND_TAG_MOVING_GRAB = 2, LAYER_CLIMB = 0x76, LAYER_WALK = 0x8A,
    JUMP_VEL_Y = (int32_t)0xFFF8D55D, HOP_SPEED = (int32_t)0xFFFB0000, SLIDE_SPEED = (int32_t)0xFFFC0000, ENTRY_X = 0, ENTRY_Y = 2, ENTRY_HEIGHT = 4,
    SOUND_JUMP = 0x1D, SOUND_LAND = 0x42, SOUND_FALL = 0x4F, SOUND_CLIMB_A = 0xBB, SOUND_CLIMB_B = 0xBC, FLAG_CLIMB_END_ADJUST = 0x23
};

/* plays a sound effect when effects are on (-0x6E24) */
static void play(uint8_t id) { if (gs.sfx_enabled) audio_effect_play(id); }
/* spawns a template into the first list */
static Object *spawn_sprite(Object *self, uint32_t tpl, OwnerState *o) { return container_spawn_in_list_a(self, tpl, o); }
/* negates a value when facing left */
static int32_t mirrored(const OwnerState *o, int32_t v) { return (o->base_attr & ATTR_HFLIP) ? -v : v; }
void meeko_move_hull(OwnerState *o) { collision_move_actor(o, -16, -16, 16, 0); }                    /* ROM 0x56AF2 */
static void move_hull(OwnerState *o) { meeko_move_hull(o); }
/* signed word of a ROM list entry */
static int16_t entry_word(uint32_t e, unsigned off) { return (int16_t)rom16(e + off); }
/* actor origin from anchor and position */
static void origin_from_position(OwnerState *o) {
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x); gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}
/* x = the x of the climb entry found (fraction cleared), the actor origin follows */
/* stands on the climb entry's x */
static void stand_on_climb_x(OwnerState *o, int16_t dx) {
    o->x = (int32_t)((uint32_t)(uint16_t)(int16_t)(entry_word(meeko.found_climb, ENTRY_X) + dx) << 16);
    origin_from_position(o);
}
static void pad_forward_back(OwnerState *o) {                                                       /* approach 0x6000 -> +-WALK_SPEED, no third branch */
    if (o->events & OWNER_INPUT_FORWARD) owner_approach(o, &o->vel_x, WALK_SPEED, 0x6000, 1);
    else if (o->events & OWNER_INPUT_BACK) owner_approach(o, &o->vel_x, -WALK_SPEED, 0x6000, 1);
}
static void clear_touched(OwnerState *o) {                                                          /* bclr #3,(a1) ; -0x6B7C events &= ~4 */
    o->events &= ~EV_BIT_0_3;
    if (meeko.touched) meeko.touched->events &= ~4u;
}

enum { GROUND_DEPTH = 4, FEET_OFFSET = 0x1C };

/* ---- walking (templates 0x57186.., 0x5720E..) ---- */
/* ROM 0x5765A / 0x59B4E / 0x5A8C0: empty state parts (the original is a single rts) */
static void nothing(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }        /* ROM 0x5765A: rts */

/* ROM 0x57972 */
static void walk_start_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if ((o->ground_ref >> SLOPE_TAG_SHIFT) == GROUND_TAG_MOVING_GRAB) { o->events &= ~EV_ON_GROUND; o->vel_x = mirrored(o, WALK_SPEED); }
    meeko.sprite = spawn_sprite(self, 0x579CE, o);
    spawn_sprite(self, 0x579E2, o);                                                                 /* timer trigger */
}
/* ROM 0x579F4 */
static void walk_start_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (o->events & EV_ENTER) { o->events &= ~EV_ENTER; if (!(o->events & 0x3000)) o->events |= EV_GROUND_BELOW; }
    owner_approach(o, &o->vel_x, 0x28000, 0x8000, 1);
    meeko_find_climbables(o);
    if (!(o->events & EV_FRAME_A) && meeko.sprite->data.sprite_actor.frame_request == 2) { o->events |= EV_FRAME_A; o->events &= ~EV_FRAME_B; }
    if (!(o->events & EV_FRAME_B) && meeko.sprite->data.sprite_actor.frame_request == 4) { o->events &= ~EV_FRAME_A; o->events |= EV_FRAME_B; }
    move_hull(o);
}
/* ROM 0x57CA0 */
static void touch_end_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (o->events & EV_BIT_0_3) { o->events &= ~EV_BIT_0_3; if (meeko.touched) meeko.touched->events &= ~4u; }
    spawn_sprite(self, 0x57CD2, o);
}
/* ROM 0x57DA2: the jump */
static void jump_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->layer = LAYER_WALK; o->base_attr &= (uint16_t)~ATTR_VFLIP;
    o->vel_x = mirrored(o, WALK_SPEED); o->vel_y = JUMP_VEL_Y;
    meeko.previous_x = (uint16_t)gs.actor_origin_x;
    spawn_sprite(self, 0x57DEA, o);
}

/* ---- falling / landing ---- */
/* ROM 0x585D0 */
static void fall_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    if (!(o->events & OWNER_INPUT_FORWARD)) o->events |= EV_GROUND_BELOW;
    play(SOUND_FALL);
    spawn_sprite(self, 0x58610, o);
}
/* ROM 0x587D2 */
static void slide_init(Object *self, Object **link, OwnerState *o) {
    if (o->vel_x == mirrored(o, 0x28000)) {
        o->events &= ~EV_GROUND_BELOW;
        o->vel_x = mirrored(o, SLIDE_SPEED);
        play(SOUND_JUMP);
    }
    (void)link;
    spawn_sprite(self, 0x5883A, o);
}
/* ROM 0x588F0 */
static void hop_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->events &= ~EV_BIT_0_5; o->events &= 0xFFFB7FFFu;
    o->base_attr &= (uint16_t)~ATTR_VFLIP;
    o->vel_x = mirrored(o, HOP_SPEED); o->vel_y = JUMP_VEL_Y;
    play(SOUND_JUMP);
    spawn_sprite(self, 0x5894C, o);
}
static void hop_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x58984 */
    (void)self; (void)link;
    o->events &= ~EV_BIT_0_5;
    meeko_floor_line(o);
    move_hull(o);
}
/* ROM 0x58A52 / 0x58BCE */
static void land_init(Object *self, Object **link, OwnerState *o, uint32_t sprite) {
    (void)link;
    if (o->state_id == 3) o->events |= EV_GROUND_BELOW;
    o->state_id = 0;
    spawn_sprite(self, sprite, o);
}
/* ROM 0x58A52: landing init, first variant */
static void land_a_init(Object *self, Object **link, OwnerState *o) { land_init(self, link, o, 0x58A84); }
/* ROM 0x58BCE: landing init, second variant */
static void land_b_init(Object *self, Object **link, OwnerState *o) { land_init(self, link, o, 0x58C00); }
static void run_state(Object *self, Object **link, OwnerState *o) {                                   /* ROM 0x58AAC / 0x58C28 */
    (void)self; (void)link;
    pad_forward_back(o);
    meeko_face_velocity(o);
    meeko_floor_line(o);
    move_hull(o);
    meeko_acquire_target(o);
}

/* ---- pushing a log (template 0x5925A, 0x5935A) ---- */
static void push_state(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x592EC */
    OwnerState *log = meeko.touched;
    (void)self; (void)link;
    if (log && (log->events & 4)) {
        if (!log->log_moving_left && o->vel_x >= 0) o->vel_x = 0;
        if (!log->log_moving_right && o->vel_x <= 0) o->vel_x = 0;
        log->vel_x = o->vel_x;
    } else clear_touched(o);
    move_hull(o);
}
static void push_end_init(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x593AC */
    (void)link;
    clear_touched(o);
    spawn_sprite(self, 0x593D2, o);
}

/* ---- grabbing a trunk (templates 0x593EC, 0x59502, 0x5961C, 0x59910, 0x59A58) ---- */
static void trunk_grab_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x59462: climbing up onto the trunk from the side */
    (void)link;
    o->layer = LAYER_CLIMB;
    stand_on_climb_x(o, (o->base_attr & ATTR_HFLIP) ? 22 : -22);
    spawn_sprite(self, 0x594BC, o);
}
/* actor origin y follows the position */
static void trunk_grab_y_origin(OwnerState *o) {
    gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}
static void trunk_top_script(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x594D0 */
    (void)self; (void)link;
    stand_on_climb_x(o, 0);
    o->y -= (int32_t)(FLAG_CLIMB_END_ADJUST << 16);
    trunk_grab_y_origin(o);
}
static void trunk_hold_init(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x59578 */
    (void)link;
    o->layer = LAYER_CLIMB;
    stand_on_climb_x(o, 0);
    spawn_sprite(self, 0x595D6, o);
    play(SOUND_LAND);
}
static void trunk_climb_init(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x596E4 */
    (void)link;
    o->layer = LAYER_CLIMB; o->base_attr &= (uint16_t)~ATTR_VFLIP;
    o->vel_x = mirrored(o, 0);
    meeko.sprite = spawn_sprite(self, 0x5971E, o);
}
static void trunk_animation_events(OwnerState *o) {                                                  /* the climbing frames raise events and sounds (ROM 0x59794..0x5980A) */
    uint16_t f = meeko.sprite->data.sprite_actor.frame_request;
    if (!(o->events & EV(1, 5)) && f == 1) { play(SOUND_CLIMB_A); o->events |= EV(1, 5); o->events &= ~EV(1, 6); }
    if (!(o->events & EV(1, 6)) && f == 4) { play(SOUND_CLIMB_B); o->events &= ~EV(1, 5); o->events |= EV(1, 6); }
}
static void trunk_climb_state(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x59732: pad up/down moves along the trunk */
    int16_t top;
    (void)self; (void)link;
    if (o->events & EV_BIT_0_2) o->y += (int32_t)(2 << 16);
    if (o->events & 0x100) {
        top = (int16_t)(entry_word(meeko.found_climb, ENTRY_Y) - entry_word(meeko.found_climb, ENTRY_HEIGHT));
        if (top <= (int16_t)(o->y >> 16)) {
            o->y -= (int32_t)(0x18000);
            if (!meeko.sprite->data.sprite_actor.timer) meeko.sprite->data.sprite_actor.timer = 1;
        } else meeko.sprite->data.sprite_actor.timer = 0;
    } else meeko.sprite->data.sprite_actor.timer = 0;
    trunk_animation_events(o);
    meeko_climb_range_check(o);
}
static void trunk_slide_state(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x599A6 */
    (void)self; (void)link;
    if ((int16_t)(entry_word(meeko.found_climb, ENTRY_Y) - entry_word(meeko.found_climb, ENTRY_HEIGHT)) <= (int16_t)(o->y >> 16)) {
        meeko_climb_range_check(o);
        if ((o->events & EV_BIT_0_2) || o->vel_y == 0) goto hold;
        move_hull(o);
        return;
    }
hold:
    o->events |= EV_GROUND_BELOW; o->vel_y = 0; meeko.previous_x = (uint16_t)gs.actor_origin_x;
    move_hull(o);
}


/* ---- climbing down the trunk head first (template 0x59A58) ---- */
/* ROM 0x59B68 */
static void trunk_down_state(Object *self, Object **link, OwnerState *o) {
    SpriteActorData *sp = &meeko.sprite->data.sprite_actor; uint32_t e = meeko.found_climb; uint32_t seg;
    (void)self; (void)link;
    if (o->events & EV_BIT_0_2) o->y += (int32_t)(2 << 16);
    if (o->events & 0x200) {                                                                          /* pad down */
        if (!(o->events & EV_BIT_0_2)) o->y += (int32_t)(2 << 16);
        if (!sp->timer) sp->timer = 1;
    } else sp->timer = 0;
    trunk_animation_events(o);
    seg = collision_ground_below((int16_t)(o->x >> 16), (int16_t)((o->y >> 16) + FEET_OFFSET), GROUND_DEPTH);   /* ground under the feet: leave the trunk */
    if (seg) { meeko.ground_below = seg; o->events |= EV_FRAME_B; }
    meeko_climb_range_check(o);
    if ((int16_t)(o->y >> 16) >= entry_word(e, ENTRY_Y)) {                                           /* not below the foot of the trunk */
        o->y = (int32_t)(((uint32_t)(uint16_t)entry_word(e, ENTRY_Y) << 16) | ((uint32_t)o->y & 0xFFFF));
        gs.actor_origin_y = entry_word(e, ENTRY_Y);
    }
}
/* ROM 0x59DC6: steps off the trunk onto the ground found below and stands there */
static void trunk_step_off(Object *self, Object **link, OwnerState *o) {
    int16_t dx = (o->base_attr & ATTR_HFLIP) ? -14 : 14; (void)self; (void)link;
    o->x = (int32_t)((((uint32_t)(uint16_t)((int16_t)(o->x >> 16) + dx)) << 16) | ((uint32_t)o->x & 0xFFFF));
    if (meeko.ground_below) collision_actor_stand_on_slope(o, meeko.ground_below, (int16_t)((int16_t)(o->x >> 16) - rom16((meeko.ground_below & 0xFFFFFF) + 0x18)));
    origin_from_position(o);
}

static void face_pad_a_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x59E70 */
    (void)link;
    if (!(o->events & 0x400)) o->base_attr &= (uint16_t)~ATTR_HFLIP; else o->base_attr |= ATTR_HFLIP;
    spawn_sprite(self, 0x59EA4, o);
}
static void face_pad_b_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x59F16 */
    (void)link;
    if (!(o->events & 0x400)) o->base_attr &= (uint16_t)~ATTR_HFLIP; else o->base_attr |= ATTR_HFLIP;
    spawn_sprite(self, 0x59F4A, o);
}
static void land_sound_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x5A2A4 */
    (void)link;
    o->layer = LAYER_CLIMB;
    play(SOUND_LAND);
    spawn_sprite(self, 0x5A2D8, o);
}

/* ---- jumping across to a wall list entry (template 0x5A2F6, ROM 0x5A34C) ---- */
static void wall_jump_init(Object *self, Object **link, OwnerState *o) {
    uint32_t e = meeko.found_wall;
    (void)link;
    o->x = (int32_t)(((uint32_t)(uint16_t)entry_word(e, 6) << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)(uint16_t)entry_word(e, 8) << 16) | ((uint32_t)o->y & 0xFFFF));
    o->vel_x = 0;
    if (collision_actor_land_at(o, (int16_t)(o->x >> 16), (int16_t)(o->y >> 16), 0x0A)) {
        gs.actor_origin_x = (int16_t)(o->x >> 16); gs.actor_origin_y = (int16_t)(o->y >> 16);
        player.switch_lock = (uint8_t)(player.switch_lock + rom8(e + 0xD));
        if (rom8(e + 0xC) && gs.player_character_id == 2) camera_jump_to((int16_t)(gs.actor_origin_x - 0xA0), (int16_t)(gs.actor_origin_y - 0xB4));
        spawn_sprite(self, 0x5A40A, o);
    } else world_spawn(0x5A42E);                                                                       /* ROM 0x5A420 (the original hits an illegal instruction first) */
}

/* ---- talking / the target region (template 0x5AC62..) ---- */
static void talk_init(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x5AC96 */
    Object *g;
    (void)link;
    g = world_spawn(0x5ACF8);
    if (g) meeko.talk_actor = g->data.container.actor;
    o->events &= ~EV_ENTER;
    spawn_sprite(self, 0x5ACE4, o);
}
static void talk_state(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x5ACCE */
    (void)self; (void)link;
    meeko_step(o);
    if (!meeko.target_found) o->events |= EV_ENTER;
}
static void talk_turn_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x5AD88 */
    (void)self; (void)link;
    meeko_step(o);
    if (meeko.target_found) { o->events |= EV_ENTER; o->base_attr ^= ATTR_HFLIP; }
}


/* ---- the intro: Meeko hangs upside down on the tree, drops when Pocahontas comes near and meets her (templates 0x5A6FE..0x5A9BE) ---- */
enum { INTRO_TREE_X = 0x1B0, INTRO_TREE_Y = 0x1FB, INTRO_NEAR = 0x80, INTRO_FALL_STEP = 0x20000, INTRO_GROUND_DEPTH = 4, INTRO_FEET = 0x1C, INTRO_SIDE = 14,
       INTRO_ORIGIN_DEPTH = 0x12 };

/* ROM 0x5A72C (init of the watcher group 0x5A6FE): hidden until the level script needs it */
static void intro_watch_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->cull_flags = OWNER_CULL_NEVER; o->events &= ~EV_GROUND_BELOW; }
/* ROM 0x5A73A: once Meeko stands idle (state 1) he is sent to the tree: the controller of the playing state switches to template 0x5A762 */
static void intro_watch_state(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    if (gs.meeko_actor->state_id != 1) return;
    meeko.next_state_tpl = 0x5A762;
    gs.meeko_actor->events |= 0x80000000u;
    o->events |= EV_GROUND_BELOW;
}
/* ROM 0x5A7CA (init of the hanging state, after the sprite 0x5A802 was spawned) */
static void intro_hang_init(Object *self, Object **link, OwnerState *o) {
    SpriteActorData *sp = &meeko.sprite->data.sprite_actor; (void)self; (void)link;
    sp->timer = 0;
    sp->frame_request = (uint16_t)(rom16(sp->anim) - 1);                          /* the last frame: hanging */
    o->x = (o->x & 0xFFFFu) | ((uint32_t)INTRO_TREE_X << 16);
    o->y = (o->y & 0xFFFFu) | ((uint32_t)INTRO_TREE_Y << 16);
    player.switch_lock = 1;                                                         /* no switching of characters during the intro */
    meeko.in_play = 0;
}
/* ROM 0x5A816: Pocahontas within 0x80 pixels of the tree: Meeko lets go */
static void intro_hang_state(Object *self, Object **link, OwnerState *o) {
    int32_t dx = (int16_t)(player.object->x >> 16) - (int16_t)(o->x >> 16); (void)self; (void)link;
    if (dx < 0) dx = -dx;
    if (dx <= INTRO_NEAR) o->events |= EV_GROUND_BELOW;
}
/* ROM 0x5A8DA: falling at a constant speed; when ground is found below the feet the fall ends */
static void intro_fall_state(Object *self, Object **link, OwnerState *o) {
    uint32_t seg; (void)self; (void)link;
    o->y += INTRO_FALL_STEP;
    if (!meeko.sprite->data.sprite_actor.timer) meeko.sprite->data.sprite_actor.timer = 1;
    seg = collision_ground_below((int16_t)(o->x >> 16), (int16_t)((o->y >> 16) + INTRO_FEET), INTRO_GROUND_DEPTH);
    if (seg) { meeko.ground_below = seg; o->events |= EV_GROUND_BELOW; }
}
/* ROM 0x5A9FE (init of the last intro state): Meeko steps beside Pocahontas and the hint is shown */
static void intro_land_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    o->base_attr &= (uint16_t)~ATTR_VFLIP;
    o->x += (uint32_t)((int32_t)((o->base_attr & ATTR_HFLIP) ? -INTRO_SIDE : INTRO_SIDE) << 16);
    if (meeko.ground_below)
        collision_actor_stand_on_slope(o, meeko.ground_below, (int16_t)((int16_t)(o->x >> 16) - rom16((meeko.ground_below & 0xFFFFFF) + 0x18)));
    origin_from_position(o);
    gs.meeko_actor->events &= 0x7FFFFFFFu;
    player.switch_lock = 0;
    text_message_show(ROM_TEXT_HINT_SWITCH);
    spawn_sprite(self, 0x5AA90, o);                                  /* the state's sprite (its code at 0x5AAA4 is never run) */
}

/* ---- hit response of Meeko (ROM 0x56CEC): contact with a floating log (group bit 3) or an enemy (bit 5) ---- */
enum { HIT_GROUP_LOG = 8, HIT_GROUP_ENEMY = 0x20, TARGET_LOG_BIT = 2, STATE_MEEKO_WALK = 3, STATE_LOG_IDLE = 1,
       PUSH_REACH = 0x60000, EV_PUSHING = 0x8000000, EV_LOG_PUSHED = 4, EV_HURT = 0x20000000 };
static void hit_log_contact(OwnerState *me, OwnerState *log) {                                    /* ROM 0x56D22 */
    int32_t reach = PUSH_REACH, meeko_x, log_x, lo, hi; int me_flipped = (me->base_attr & ATTR_HFLIP) != 0;
    if (me->events & 0x40000000) return;
    if (!(log->target_groups & TARGET_LOG_BIT)) return;
    if (me->state_id != STATE_MEEKO_WALK || log->state_id != STATE_LOG_IDLE) return;
    if (me_flipped) reach = -reach;
    meeko_x = owner_world_x_long(me) + reach;
    floating_log_contact_range(log, &log_x, &lo, &hi);
    if (!(lo > meeko_x || hi < meeko_x)) return;                                                    /* Meeko is inside the log's range: no push */
    if (log_x >= meeko_x) {                                                                         /* the log is ahead on the right: push it right */
        if (me->vel_x <= 0 || me_flipped || !log->log_moving_left) return;
    } else {
        if (me->vel_x >= 0 || !me_flipped || !log->log_moving_right) return;
    }
    me->events |= EV_PUSHING; log->events |= EV_LOG_PUSHED; meeko.touched = log;
}
static void meeko_hit_response(OwnerState *me, OwnerState *other) {                                 /* ROM 0x56CEC */
    if (other->group_bit & HIT_GROUP_LOG) hit_log_contact(me, other);
    else if ((other->group_bit & HIT_GROUP_ENEMY) && other->character_id == 6) me->events |= EV_HURT;
}

static void meeko_fall_sound(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x57F8E */
    (void)self; (void)link; (void)o; play(SOUND_FALL);
}
static void trunk_reach_top(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x595EA: onto the top of the trunk */
    (void)self; (void)link;
    o->x = (int32_t)((uint32_t)(uint16_t)entry_word(meeko.found_climb, ENTRY_X) << 16);
    o->y = (int32_t)((uint32_t)o->y - (0x44u << 16));
    gs.actor_origin_x = (int16_t)((o->x >> 16) + o->anchor->x); gs.actor_origin_y = (int16_t)((o->y >> 16) + o->anchor->y);
}

/* ---- templates that nothing in the ROM enters (0x56E20, 0x5862E, 0x586D0, 0x59F5E, 0x5A16C); ported because they are part of Meeko ---- */
/* free flight under the pad, probably a development aid */
static void free_fly_ctrl(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x56E38 */
    (void)link;
    player_read_pad(o);
    if (o->events & EV(3, 0)) { o->initial_frame = 0; container_enter_template(self, 0x56B84, o); }
}
static void free_fly_init(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x56E5A */
    (void)link;
    o->state_id = 0;
    spawn_sprite(self, 0x56E8E, o);
    spawn_sprite(self, 0x56F0A, o);                                                                  /* camera controller */
}
static void free_fly_state(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x56EA2 */
    (void)self; (void)link;
    o->events &= ~(uint32_t)EV(2, 7);
    o->vel_x = 0; o->vel_y = 0;
    if (o->events & 0x100) o->vel_y = -0x40000;
    if (o->events & 0x200) o->vel_y = 0x40000;
    if (o->events & 0x400) o->vel_x = -0x40000;
    if (o->events & 0x800) o->vel_x = 0x40000;
    move_hull(o);
}
/* a rebound off a wall */
static void rebound_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x58646 */
    (void)link;
    if (o->events & EV(2, 7)) { o->initial_frame = 0; container_enter_template(self, 0x586D0, o); }
}
static void rebound_init(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x58662 */
    (void)link;
    o->state_id = 0;
    o->vel_x = (int32_t)(0u - (uint32_t)o->vel_x) >> 1;
    play(SOUND_JUMP);
    spawn_sprite(self, 0x586A2, o);
}
static void rebound_state(Object *self, Object **link, OwnerState *o) {                              /* ROM 0x586B6 */
    (void)self; (void)link;
    owner_approach(o, &o->vel_y, 0x70000, 0x5555, 0);
    move_hull(o);
}
static void rebound_land_ctrl(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x586E8 */
    (void)link;
    if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, 0x56F18, o); }
}
static void rebound_land_init(Object *self, Object **link, OwnerState *o) {                          /* ROM 0x58704 */
    (void)link;
    o->state_id = 0;
    o->events &= ~(uint32_t)EV(1, 2);
    o->vel_x = 0;                                                                                    /* the ROM negates 0 here when flipped */
    spawn_sprite(self, 0x5873A, o);
}
static void rebound_land_state(Object *self, Object **link, OwnerState *o) {                         /* ROM 0x5874E */
    (void)self; (void)link; move_hull(o);
}
/* a steerable drop that can catch a climbable trunk */
static void drop_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x59F76 */
    uint32_t next = 0;
    (void)link;
    if ((o->events & 0x10008000u) == 0x10000000u) next = 0x58DD4;
    else {
        if (o->events & EV(2, 7)) o->vel_y = 0;                                                      /* ROM 0x5A162 */
        if (o->events & EV(2, 7)) next = 0x56F18;
        else if (o->events & EV(1, 3)) next = 0x5AC62;
        else if ((o->events & 0x01200000u) == 0x01200000u) next = 0x5A16C;
        else if (o->events & EV(0, 5)) next = 0x58864;
        else if (o->events & EV(0, 0)) next = 0x5A232;
    }
    if (next) { o->initial_frame = 0; container_enter_template(self, next, o); }
}
static void drop_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x5A020 */
    (void)link;
    o->state_id = 0xC;
    o->events &= 0xFED7FFFFu;
    if (o->base_attr & ATTR_VFLIP) o->events |= EV(1, 5);
    o->base_attr &= (uint16_t)~ATTR_VFLIP;
    o->vel_x = mirrored(o, WALK_SPEED);
    meeko.previous_x = (uint16_t)gs.actor_origin_x;
    spawn_sprite(self, 0x5A076, o);
}
static void drop_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x5A08A */
    (void)self; (void)link;
    owner_approach(o, &o->vel_y, 0x70000, 0x5555, 0);
    if (o->events & OWNER_INPUT_FORWARD) owner_approach(o, &o->vel_x, WALK_SPEED, 0x6000, 1);
    if (o->events & OWNER_INPUT_BACK) owner_approach(o, &o->vel_x, -WALK_SPEED, 0x6000, 1);
    if (o->vel_x != 0) {
        o->base_attr &= (uint16_t)~ATTR_HFLIP;
        if (o->vel_x < 0) o->base_attr |= ATTR_HFLIP;
    }
    meeko_find_climbables(o);
    meeko_snap_to_climb(o);
    meeko_floor_line(o);
    move_hull(o);
    meeko_acquire_target(o);
}
static void drop_catch_ctrl(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x5A184 */
    uint32_t next = 0;
    (void)link;
    if (o->events & EV(1, 3)) next = 0x5AC62;
    else if (o->events & EV(0, 5)) next = 0x58864;
    else if (o->events & EV(1, 2)) next = 0x59A58;
    if (next) { o->initial_frame = 0; container_enter_template(self, next, o); }
}
static void drop_catch_init(Object *self, Object **link, OwnerState *o) {                            /* ROM 0x5A1D2 */
    (void)link;
    o->state_id = 0;
    o->events &= 0xFFF3FFFFu;
    o->layer = LAYER_CLIMB;
    play(SOUND_CLIMB_A);
    spawn_sprite(self, 0x5A214, o);
}
static void drop_catch_state(Object *self, Object **link, OwnerState *o) {                           /* ROM 0x5A228 */
    (void)self; (void)link; move_hull(o); meeko_acquire_target(o);
}

void objscripts_register_meeko_states(void) {
    script_register(0x56E38, free_fly_ctrl);      script_register(0x56E5A, free_fly_init);      script_register(0x56EA2, free_fly_state);
    script_register(0x58646, rebound_ctrl);       script_register(0x58662, rebound_init);       script_register(0x586B6, rebound_state);
    script_register(0x586E8, rebound_land_ctrl);  script_register(0x58704, rebound_land_init);  script_register(0x5874E, rebound_land_state);
    script_register(0x59F76, drop_ctrl);          script_register(0x5A020, drop_init);          script_register(0x5A08A, drop_state);
    script_register(0x5A184, drop_catch_ctrl);    script_register(0x5A1D2, drop_catch_init);    script_register(0x5A228, drop_catch_state);
    script_register(0x57F8E, meeko_fall_sound); script_register(0x595EA, trunk_reach_top);
    script_register(0x5765A, nothing);
    script_register(0x57972, walk_start_init);   script_register(0x579F4, walk_start_state);
    script_register(0x57CA0, touch_end_init);    script_register(0x57DA2, jump_init);
    script_register(0x585D0, fall_init);         script_register(0x587D2, slide_init);
    script_register(0x588F0, hop_init);          script_register(0x58984, hop_state);
    script_register(0x58A52, land_a_init);       script_register(0x58AAC, run_state);
    script_register(0x58BCE, land_b_init);       script_register(0x58C28, run_state);
    script_register(0x592EC, push_state);        script_register(0x593AC, push_end_init);
    script_register(0x59462, trunk_grab_init);   script_register(0x594D0, trunk_top_script);
    script_register(0x59578, trunk_hold_init);   script_register(0x596E4, trunk_climb_init);
    script_register(0x59732, trunk_climb_state); script_register(0x59B4E, nothing);
    script_register(0x599A6, trunk_slide_state); script_register(0x59B68, trunk_down_state); script_register(0x59DC6, trunk_step_off);
    script_register(0x59E70, face_pad_a_init);   script_register(0x59F16, face_pad_b_init);
    script_register(0x5A2A4, land_sound_init);   script_register(0x5A34C, wall_jump_init);
    script_register(0x5AC96, talk_init);         script_register(0x5ACCE, talk_state);
    script_register(0x5AD88, talk_turn_state);
    script_register(0x5A72C, intro_watch_init);  script_register(0x5A73A, intro_watch_state);
    script_register(0x5A7CA, intro_hang_init);   script_register(0x5A816, intro_hang_state);
    script_register(0x5A8C0, nothing);           script_register(0x5A8DA, intro_fall_state);
    script_register(0x5A9FE, intro_land_init);
    hit_response_register(0x56CEC, meeko_hit_response);
}
