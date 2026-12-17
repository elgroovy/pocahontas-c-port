#include <stdio.h>
#include "player/player_states.h"
#include "player/player.h"
#include "object/owner_motion.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "audio_ctl.h"
#include "collision/ground.h"
#include "meeko/meeko.h"
#include "game.h"

enum { ATTR_WORD_OFFSET = 4, CTRL_OFFSET = 0x18, STATE_OFFSET = 0xC, INIT_OFFSET = 0x10, FIELD_VEL_X = 0x2A, FIELD_VEL_Y = 0x2E, UNUSED_BYTE = 255 };

/* C only: interpreter of the generated state data: definition of a template */
static const PlayerStateDef *def_by_tpl(uint32_t tpl) {
    unsigned i;
    for (i = 0; i < player_state_def_count; i++) if (player_state_defs[i].tpl == tpl) return &player_state_defs[i];
    return 0;
}
/* C only: interpreter of the generated state data: definition by state script address */
static const PlayerStateDef *def_by_state(uint32_t addr) {
    unsigned i;
    for (i = 0; i < player_state_def_count; i++) if ((rom32(player_state_defs[i].tpl + STATE_OFFSET) & 0xFFFFFF) == addr) return &player_state_defs[i];
    return 0;
}

/* C only: interpreter: one btst/branch rule of a controller */
static int rule_holds(const StateRule *r, uint32_t ev) {
    switch (r->test) {
    case RULE_SET:   return (ev & OWNER_EVENT_BYTE_BIT(r->byte, r->bit)) != 0;
    case RULE_CLEAR: return (ev & OWNER_EVENT_BYTE_BIT(r->byte, r->bit)) == 0;
    case RULE_ALL:   return (ev & r->mask) == r->mask;
    case RULE_ANY:   return (ev & r->mask) != 0;
    case RULE_MASK_EQ: return (ev & r->mask) == r->value;
    default:         return (ev & r->mask) == 0;
    }
}

/* C only: interpreter: the controller of a data driven template (its ROM code is at template+0x18) */
static void generic_ctrl(Object *self, Object **link, OwnerState *o) {
    const PlayerStateDef *d = def_by_tpl(self->data.container.ctrl - CTRL_OFFSET);
    const StateRule *rules; unsigned n, i;
    if (!d) return;
    uint32_t tail;
    if (d->ncam && player_on_camera_line()) { rules = d->cam_rules; n = d->ncam; tail = d->cam_tail; } else { rules = d->rules; n = d->nrules; tail = d->ctrl_tail; }
    for (i = 0; i < n; i++) {
        if (!rule_holds(&rules[i], o->events)) continue;
        if (rules[i].call & RF_SOUND) { if (gs.sfx_enabled) audio_effect_play((uint8_t)(rules[i].call >> 8)); }
        if (rules[i].call & RF_CALL) {
            uint32_t before = self->data.container.ctrl;
            script_run(rules[i].tpl, self, link, o);
            if (self->data.container.ctrl != before) return;                              /* the helper entered another template */
            continue;
        }          /* helper subroutine: a port registered under its ROM address */
        if (!(rules[i].call & RF_KEEP_FRAME)) o->initial_frame = 0;                       /* clr.w $5A of the original's enter sequence */
        container_enter_template(self, rules[i].tpl, o); return;
    }
    if (tail) script_run(tail, self, link, o);   /* the part of the controller the generator did not decode */
}

/* bset/bclr #bit,byte(a1): byte 4 addresses the attribute word (flips), the other bytes the event long */
/* C only: interpreter: bset/bclr of one bit */
static void apply_bit(OwnerState *o, unsigned byte, unsigned bit, int set) {
    if (byte == ATTR_WORD_OFFSET) {
        uint16_t a = (uint16_t)(1u << bit);
        if (set) o->base_attr |= a; else o->base_attr &= (uint16_t)~a;
        return;
    }
    { uint32_t m = OWNER_EVENT_BYTE_BIT(byte, bit); if (set) o->events |= m; else o->events &= ~m; }
}
/* C only: interpreter: the bit list of an init script */
static void apply_bits(OwnerState *o, const int8_t bits[2][2], int set) {
    unsigned i;
    for (i = 0; i < 2; i++) if ((uint8_t)bits[i][0] != UNUSED_BYTE) apply_bit(o, (uint8_t)bits[i][0], (uint8_t)bits[i][1], set);
}

/* C only: interpreter: the init script of a data driven template */
static void generic_init(Object *self, Object **link, OwnerState *o) {
    const PlayerStateDef *d = def_by_tpl(container_init_template());
    if (!d) return;
    if (d->state_id >= 0) o->state_id = (uint8_t)d->state_id;
    o->events &= d->clear_events;
    apply_bits(o, d->clear_bits, 0); apply_bits(o, d->set_bits, 1);
    for (unsigned i = 0; i < d->niops; i++) {
        const InitOp *op = &d->iops[i];
        if (op->kind == IOP_CLEAR_EVENTS) o->events &= (uint32_t)op->value;                                   /* andi.l #mask,(a1) */
        else if (op->kind == IOP_BIT_CLEAR || op->kind == IOP_BIT_SET) {                                   /* bclr / bset #bit,byte(a1), value = byte << 8 | bit */
            apply_bit(o, (unsigned)(op->value >> 8) & 0xFF, (unsigned)op->value & 0xFF, op->kind == IOP_BIT_SET);
        }
        else if (op->kind == IOP_FLIP) o->base_attr ^= OWNER_HFLIP;
        else if (op->kind == IOP_VEL_Y) o->vel_y = op->value;
        else if (op->kind == IOP_MEEKO_MARK_X) meeko.previous_x = (uint16_t)gs.actor_origin_x;
        else if (op->kind == IOP_CAMERA_Y) gs.camera_target_y = (int16_t)(op->value + (int16_t)player.camera_offset_y);   /* camera target = offset + player camera_offset_y */
        else if (op->kind == IOP_CAMERA_X) gs.camera_target_x = (int16_t)(op->value + (int16_t)player.camera_offset_x);
        else if (op->kind == IOP_PROBE) player_probe_move(o, (int16_t)(op->value >> 16), (int16_t)op->value);
        else if (op->kind == IOP_SOUND) player_play_state_sound((uint8_t)op->value);
        else if (op->kind == IOP_SOUND_PLAIN) { if (gs.sfx_enabled) audio_effect_play((uint8_t)op->value); }
        else if (op->kind == IOP_SAVE_POS) player.saved_position = ((uint32_t)(uint16_t)(o->x >> 16) << 16) | (uint16_t)(o->y >> 16);
        else if (op->kind == IOP_RESTORE_POS) { o->x = (int32_t)(((uint32_t)o->x & 0xFFFF) | (player.saved_position & 0xFFFF0000u)); o->y = (int32_t)(((uint32_t)o->y & 0xFFFF) | (player.saved_position << 16)); }
        else if (op->kind == IOP_MARK_Y) player.fall_mark = (player.fall_mark & 0xFFFF) | ((uint32_t)(uint16_t)gs.actor_origin_y << 16);
        else if (op->kind == IOP_SLOPE_VEL) player_add_slope_vertical_velocity(o, (int16_t)op->value);
        else if (op->kind == IOP_RESTORE_ORIGIN) { gs.actor_origin_x = (int16_t)(player.saved_position >> 16); gs.actor_origin_y = (int16_t)player.saved_position; }
        else if (op->kind == IOP_CLEAR_GROUND) { o->ground_ref = 0; o->ground_surface = 0; }
        else if (op->kind == IOP_HEALTH) player.health = (uint8_t)op->value;
        else if (op->kind == IOP_VEL_X) o->vel_x = op->value;
        else o->vel_x = (o->base_attr & OWNER_HFLIP) ? -op->value : op->value;
    }
    if (d->clear_trigger) player.trigger_line = 0;
    if (d->sprite_tpl) {
        Object *sprite = container_spawn_in_list_a(self, d->sprite_tpl, o);
        if (d->set_template) player.pose_sprite = sprite;                           /* move.l a2,-0x6D06(a5): a2 = the sprite just spawned */
        if (o->character_id == 2) meeko.sprite = sprite;                          /* Meeko's tails read the sprite (ROM -0x6B74) */
    }
    if (d->init_tail) script_run(d->init_tail, self, link, o);
}

/* C only: interpreter: the state script of a data driven template */
static void generic_state(Object *self, Object **link, OwnerState *o) {
    const PlayerStateDef *d = def_by_state(self->data.container.script);
    unsigned i;
    if (!d) return;
    for (i = 0; i < d->nops; i++) {
        const StateOp *op = &d->ops[i];
        if (op->cond && !(o->events & op->cond)) continue;
        switch (op->kind) {
        case OP_APPROACH: owner_approach(o, op->field == FIELD_VEL_Y ? &o->vel_y : &o->vel_x, op->target, op->step, op->field != FIELD_VEL_Y); break;
        case OP_LEDGE_A: player_ledge_check(o, op->table); break;
        case OP_LEDGE_B: player_ledge_check_b(o, op->table); break;
        case OP_TRIGGER: player_trigger_probe(o); break;
        case OP_MOVE: player_move_standing(o); break;
        case OP_FALLING_CHECK: if (o->vel_y >= 0) o->events |= OWNER_EVENT_BYTE_BIT(1, 5); break;
        case OP_SET_CHARACTER: gs.player_character_id = (uint8_t)op->field; break;
        case OP_MEEKO_FIND: meeko_find_climbables(o); break;                      /* ROM 0x42A44 */
        case OP_MEEKO_MOVE: collision_move_actor(o, -16, -16, 16, 0); break;      /* ROM 0x56AF2 */
        case OP_FACE_VELOCITY: meeko_face_velocity(o); break;
        case OP_PAD_APPROACH: meeko_pad_approach(o, op->step, op->field); break;
        case OP_MEEKO_SNAP: meeko_snap_to_climb(o); break;
        case OP_MEEKO_FLOOR_LINE: meeko_floor_line(o); break;
        case OP_MEEKO_ACQUIRE: meeko_acquire_target(o); break;
        case OP_MEEKO_STEP: meeko_step(o); break;
        case OP_MOVE_LOW: collision_move_actor(o, -16, -32, 16, 0); break;      /* ROM 0x375DC */
        case OP_DROP_CHECK: {                                                     /* fell far enough below the marked height: event 1.5 */
            int32_t d = op->target ? (int32_t)((uint32_t)o->y - player.fall_mark) : (int16_t)((o->y >> 16) - (int16_t)(player.fall_mark >> 16));
            if (d >= op->field) o->events |= OWNER_EVENT_BYTE_BIT(1, 5);
            break; }
        default: break;
        }
    }
    if (d->state_tail) script_run(d->state_tail, self, link, o);
}

void objscripts_register_player_states(void) {
    unsigned i;
    for (i = 0; i < player_state_def_count; i++) {
        const PlayerStateDef *d = &player_state_defs[i];
        uint32_t init = rom32(d->tpl + INIT_OFFSET) & 0xFFFFFF, state = rom32(d->tpl + STATE_OFFSET) & 0xFFFFFF;
        /* a part whose tail is its own entry decoded nothing: leave it unregistered so it is reported as not ported */
        if ((d->flags & PSD_CTRL) && d->ctrl_tail != d->tpl + CTRL_OFFSET) script_register(d->tpl + CTRL_OFFSET, generic_ctrl);
        if ((d->flags & PSD_INIT) && d->init_tail != init) script_register(init, generic_init);
        if ((d->flags & PSD_STATE) && state && d->state_tail != state) script_register(state, generic_state);
    }
}
