/* Hit response of Pocahontas (ROM 0x37C8C, the response of the player actor definition 0x3729E): what happens when a hurt box of another actor
 * touches one of her hit boxes. Names: player_*. `me` is Pocahontas, `other` the actor that touched her. */
#include <stdio.h>
#include "player/player.h"
#include "object/script.h"
#include "object/owner_motion.h"
#include "object/scripts/scripts.h"
#include "text/text.h"
#include "game.h"

enum {
    GROUP_BIT_LOG = 0x8, GROUP_BIT_MEEKO = 0x2, GROUP_BIT_TRIGGER = 0x8000,            /* group bit of `other` (word at +8) */
    TARGET_POCAHONTAS = 1,                                                                /* bit of the target groups (+0xA) that names her group */
    STATE_WALK = 2, STATE_HANG = 0xD, STATE_HIT_OBJECT = 6, STATE_LOG_ONE = 1, STATE_MEEKO_LEAP = 0xE, STATE_STAND = 1, STATE_MESSAGE_ON = 9, STATE_MESSAGE_OFF = 0xA,
    EV_LOG_GROUNDED = 0x8000, EV_PUSHING = 0x8000000, EV_LOG_PUSHED = 4, EV_BLOCKED_BY_LOG = 0x10000000, EV_MEEKO_REACHED = 0x200000,
    EV_PRESSED_AGAINST = 0x100000, EV_MESSAGE_TOGGLE = 0x1000000, EV_COUNTED = 0x200000,
    CHARACTER_LOG = 0x80, CHARACTER_LOG_87 = 0x87,
    CHAR_PUSH_TARGET = 0x19, CHAR_MESSAGE_SIGN = 0x1A, CHAR_FLAG_SIGN = 0x1D,
    REACH_HANGING = 0xA0000, REACH_WALKING = 0xC0000, REACH_BLOCKED = 0x180000, ROM_HINT_SIGN_TEXT = 0x129C0, FLAG_BIT_31 = 0x80000000u
};

static void start_push(OwnerState *me, OwnerState *log) {                                  /* ROM 0x37D8A / 0x37E5C */
    me->events |= EV_PUSHING; log->events |= EV_LOG_PUSHED; player.touched_log = log;
}

/* ROM 0x37CAA: contact with a log */
static void hit_log(OwnerState *me, OwnerState *log) {
    int flipped = (me->base_attr & OWNER_HFLIP) != 0, walking;
    int32_t reach, me_x, log_x, lo, hi;
    if (!(log->target_groups & TARGET_POCAHONTAS)) return;
    if (me->state_id == STATE_WALK) { if (!(log->events & EV_LOG_GROUNDED)) return; walking = 1; reach = REACH_WALKING; }          /* ROM 0x37DA0 */
    else if (me->state_id == STATE_HANG) { if (log->events & EV_LOG_GROUNDED) return; walking = 0; reach = REACH_HANGING; }       /* ROM 0x37CCE */
    else return;
    if (log->state_id != STATE_LOG_ONE) return;
    if (flipped) reach = -reach;
    me_x = owner_world_x_long(me) + reach;
    floating_log_contact_range(log, &log_x, &lo, &hi);
    if (!(lo > me_x || hi < me_x)) return;                                                  /* inside the range of the log: nothing to push */
    if (walking) {
        if (log_x >= me_x) {                                                                /* the log is ahead on the right */
            if (me->vel_x < 0 || flipped) return;
            if (log->log_moving_left) { start_push(me, log); return; }
        } else {
            if (me->vel_x > 0 || !flipped) return;
            if (log->log_moving_right) { start_push(me, log); return; }
        }
        if (log->character_id != CHARACTER_LOG && log->character_id != CHARACTER_LOG_87) return;     /* ROM 0x37E6E: the log cannot move: she bumps */
        me_x = owner_world_x_long(me) + (flipped ? -REACH_BLOCKED : REACH_BLOCKED);
        if (lo > me_x || hi < me_x) me->events |= EV_BLOCKED_BY_LOG;
    } else {
        if (log_x >= me_x) {
            if (log->vel_x < 0 || flipped || !log->log_moving_left) return;
        } else {
            if (log->vel_x > 0 || !flipped || !log->log_moving_right) return;
        }
        start_push(me, log);
    }
}

/* ROM 0x37EE4: contact with an object of the trigger group, told apart by its character id */
static void hit_trigger_object(OwnerState *me, OwnerState *other) {
    switch (other->character_id) {
    case CHAR_PUSH_TARGET:                                                                    /* ROM 0x37F02 */
        if (me->input_locked || me->state_id != STATE_WALK || !(me->base_attr & OWNER_HFLIP)) return;
        me->events |= EV_PRESSED_AGAINST;
        player.touched_object = other;
        player.helper_kind = 5;
        me->input_locked = 1;
        me->events &= 0xFFFFF000u;
        other->state_id = STATE_HIT_OBJECT;
        break;
    case CHAR_MESSAGE_SIGN:                                                                   /* ROM 0x37F44 */
        if (me->state_id == STATE_MESSAGE_ON) {
            if (player.sign_message_open) return;
            other->events |= EV_MESSAGE_TOGGLE; player.sign_message_open = 1;
            text_message_show(ROM_HINT_SIGN_TEXT);
        } else if (me->state_id == STATE_MESSAGE_OFF && player.sign_message_open) {
            other->events |= EV_MESSAGE_TOGGLE; player.sign_message_open = 0;
        }
        break;
    case CHAR_FLAG_SIGN:                                                                      /* ROM 0x37FE4 */
        if (me->state_id != STATE_MESSAGE_ON) return;
        gs.level_event_flags |= FLAG_BIT_31; player.sign_message_open = 1;
        break;
    default: break;
    }
}

static void player_hit_response(OwnerState *me, OwnerState *other) {                      /* ROM 0x37C8C */
    if (other->group_bit & GROUP_BIT_LOG) hit_log(me, other);
    else if (other->group_bit & GROUP_BIT_TRIGGER) hit_trigger_object(me, other);
    else if (other->group_bit & GROUP_BIT_MEEKO) {                                           /* ROM 0x37FFE */
        if (me->state_id == STATE_STAND && other->state_id == STATE_MEEKO_LEAP) me->events |= EV_MEEKO_REACHED;   /* she holds out her hands */
    }
}

void objscripts_register_player_hit(void) { hit_response_register(0x37C8C, player_hit_response); }
