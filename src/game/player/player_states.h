/* Data driven player states: templates whose controller, init and state script have the usual shape are decoded from the ROM by
 * tools/gen_player_states.py into player_states_data.c and run by the generic scripts in player_states.c. */
#ifndef PLAYER_STATES_H
#define PLAYER_STATES_H
#include <stdint.h>

typedef enum { IOP_FLIP, IOP_VEL_X, IOP_VEL_Y, IOP_VEL_X_MIRRORED, IOP_CAMERA_Y, IOP_CAMERA_X, IOP_PROBE, IOP_SOUND, IOP_SOUND_PLAIN, IOP_SAVE_POS, IOP_RESTORE_POS, IOP_MARK_Y, IOP_HEALTH, IOP_SLOPE_VEL, IOP_RESTORE_ORIGIN, IOP_CLEAR_GROUND, IOP_MEEKO_MARK_X, IOP_CLEAR_EVENTS, IOP_BIT_CLEAR, IOP_BIT_SET } InitOpKind;   /* init stores: flip the actor, set a velocity (mirrored = negated when flipped) */
typedef struct InitOp { InitOpKind kind; int32_t value; } InitOp;
enum { PSD_CTRL = 1, PSD_INIT = 2, PSD_STATE = 4, PSD_MAX_RULES = 24, PSD_MAX_OPS = 12 };
typedef enum { RULE_SET, RULE_CLEAR, RULE_ALL, RULE_ANY, RULE_NONE, RULE_MASK_EQ } RuleTest;
enum { RF_CALL = 1, RF_KEEP_FRAME = 2, RF_SOUND = 0x10000 };   /* StateRule.call flags; the sound id of RF_SOUND is in bits 8..15 */
typedef enum { OP_END, OP_APPROACH, OP_LEDGE_A, OP_LEDGE_B, OP_TRIGGER, OP_MOVE, OP_MOVE_LOW, OP_DROP_CHECK, OP_FALLING_CHECK, OP_SET_CHARACTER, OP_MEEKO_FIND, OP_MEEKO_MOVE, OP_FACE_VELOCITY, OP_PAD_APPROACH, OP_MEEKO_SNAP, OP_MEEKO_FLOOR_LINE, OP_MEEKO_ACQUIRE, OP_MEEKO_STEP } OpKind;

typedef struct StateRule { RuleTest test; uint8_t bit, byte; uint32_t mask; uint32_t tpl; int call; uint32_t value; } StateRule;   /* when the test holds: enter tpl, or (call) run the subroutine at ROM address tpl and go on */
typedef struct StateOp { OpKind kind; int32_t field, target, step; uint32_t table; uint32_t cond; } StateOp;   /* cond = event mask of which one bit must be set for the operation to run (0 = always); DROP_CHECK: field = threshold, target = 1 when 16.16 */           /* APPROACH: field 0x2A vel_x / 0x2E vel_y */
typedef struct PlayerStateDef {
    uint32_t tpl; unsigned flags;                 /* which parts were decoded */
    int state_id; uint32_t clear_events; uint32_t sprite_tpl; int set_template;
    int clear_trigger;                            /* init clears player.trigger_line */
    int8_t  clear_bits[2][2], set_bits[2][2];     /* {byte, bit}; byte 255 = unused */
    int spare;
    unsigned nrules; StateRule rules[PSD_MAX_RULES]; uint32_t ctrl_tail;   /* tail: ROM address of undecoded code to run after the decoded part (0 = none) */
    unsigned ncam;   StateRule cam_rules[PSD_MAX_RULES]; uint32_t cam_tail;   /* used instead of rules while the player is on a camera trigger line */
    unsigned niops;  InitOp iops[8]; uint32_t init_tail;
    unsigned nops;   StateOp ops[PSD_MAX_OPS]; uint32_t state_tail;
} PlayerStateDef;

extern const PlayerStateDef player_state_defs[];
extern const unsigned player_state_def_count;
void objscripts_register_player_states(void);   /* call before the hand written scripts so they take precedence */
int  player_on_camera_line(void);
void player_play_state_sound(uint8_t id);   /* ROM 0x375EC */
#endif
