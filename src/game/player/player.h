/* The player (ROM 0x36000..0x3C800): a spawn_group object (template 0x37286) whose state templates are the player states, plus the
 * variables shared with the HUD, camera and level code. Names: player_* ; fields whose purpose is not known yet carry their RAM offset. */
#ifndef PLAYER_H
#define PLAYER_H
#include <stdint.h>
#include "object/owner_state.h"

typedef struct PlayerVars {
    OwnerState *object;          /* -0x6D0A: actor state of the player */
    uint32_t    next_state_tpl;  /* -0x6D0E: template the main controller switches to when event bit 6 is raised */
    uint32_t    level_hook_a, level_hook_b;   /* -0x6CA4 / -0x6CA0: level callbacks passed to player_create */
    uint32_t    saved_position;  /* -0x6D06: x << 16 | y kept by the ledge and jump states */
    uint32_t    fall_mark;  /* -0x6D02: high word = height the fall or jump started (countdown in the hard landing) */
    uint32_t    trigger_line;  /* -0x6CFA: ROM/arena address of the trigger line the player is on (0 = none) */
    struct Object *pose_sprite;     /* -0x6D06 used as a pointer: the sprite actor spawned by the init of the current state (a2 after object_spawn_to_list); the ledge checks read its frame */
    OwnerState *touched_log;     /* -0x6D30: the log Pocahontas is pushing (set by player_hit_response) */
    OwnerState *touched_object;  /* -0x6D2C: the object she is pressed against (character 0x19 contact) */
    uint32_t    trigger_lines;   /* -0x6CA8: ROM list of trigger lines (10-byte entries x1, y, x2, type, ..., 0x8000 ends) set by the level */
    uint8_t     health;          /* -0x6CEE: 0..8 (0xFF = HUD hidden) */
    uint8_t     health_shown;    /* -0x6CED: value whose icon tiles are in VRAM */
    uint8_t     sign_message_open;  /* -0x6CF4: a sign's message was triggered and the player has not stepped away */
    uint8_t     press_latch;  /* -0x6CF5: a press is held back while the state keeps pressed buttons */
    uint8_t     helper_kind;  /* -0x6CF6: which animal helper was touched (0xFF = none; Start pauses only then) */
    uint8_t     switch_lock;  /* -0x6CF0: non-zero blocks switching between Pocahontas and Meeko (counted up and down) */
    uint8_t     glide_used;  /* -0x6CEF: a glide was already started during this fall */
    uint8_t     respawn_requested;  /* -0x6CE9: put the player back at the respawn point */
    uint8_t     underwater;  /* -0x6CEC: the player is under water */
    uint8_t     fast_stroke;  /* -0x6CEB: A was pressed during this swimming stroke */
    uint16_t    forced_attr;  /* -0x6D24: attribute bits OR'ed into the player every frame */
    uint16_t    camera_offset_x;  /* -0x6D1A: horizontal camera target offset */
    uint16_t    camera_offset_y;  /* -0x6D18: vertical camera target offset */
    int32_t     ambient_vel_x, ambient_vel_y;  /* -0x6D16 / -0x6D12: added to the velocity by player_apply_ambient_velocity */
    uint32_t    event_zone_list;  /* -0x6CE4: ROM list of boxes that raise an event while the player is inside */
    uint32_t    priority_zone_list;  /* -0x6AF8: ROM list of boxes where the player is drawn in front */
    uint16_t    hud_vram;        /* -0x6D1C: VRAM address of the health icon tiles */
    uint16_t    lives_at_start;  /* -0x6D20 */
} PlayerVars;
extern PlayerVars player;

void player_create(uint32_t hook_a, uint32_t hook_b, int x, int y, uint16_t attr);   /* ROM 0x370AA */
void player_read_pad(OwnerState *o);                                                  /* ROM 0x37442 */
void objscripts_register_player(void);
void objscripts_register_player_hit(void);                                            /* ROM 0x37C8C */
void objscripts_register_player_idle(void);
void objscripts_register_player_tails(void);
void player_lose_life(void);                                                         /* ROM 0x37C68 */
void objscripts_register_player_water(void);                                         /* ROM 0x3CCA4, 0x3FCA0 .. 0x42290 */
void     objscripts_register_player_helpers(void);
void player_water_line_effect(OwnerState *o);                                        /* ROM 0x3FCA0 */
void objscripts_register_player_streaks(void);                                        /* ROM 0x380DE .. 0x39A32 */
void player_effect_spawn_at(OwnerState *o);                                           /* ROM 0x3EE68 */
void objscripts_register_player_air(void);                                           /* ROM 0x3EFE4 / 0x3F02A / 0x3F064 */

/* Shared by the player states */
int      player_enter_by_pose_frame(struct Object *self, OwnerState *o, uint32_t table, uint32_t tpl);   /* ROM 0x3FA74 pattern; returns 1 when the template was entered */
void     player_probe_move(OwnerState *o, int16_t dx, int16_t dy);             /* ROM 0x3754E: tries a move of (dx, dy) pixels with the standing hull, keeps the velocity */
void     glide_leaves_spawn(unsigned sets);                                  /* ROM 0x440D0 */
void     player_full_health_reached(void);                                     /* ROM 0x71ADE */
void     player_move_standing(OwnerState *o);                                  /* ROM 0x3759C */
void     player_ledge_check(OwnerState *o, uint32_t table);                    /* ROM 0x42BE8: grab check for ledges of list a */
void     player_ledge_check_b(OwnerState *o, uint32_t table);                  /* ROM 0x42EF6: ledges of list b (level_hook_b) */
void     objscripts_register_player_walk(void);                                /* ROM 0x3CF30 / 0x3D0E6 / 0x3D14C / 0x3D3D0 */
void     objscripts_register_player_fall(void);                                /* ROM 0x3F7CE / 0x3F842 / 0x3F896, 0x3FA34 / 0x3FAAC */
uint32_t player_trigger_line_find(OwnerState *o, unsigned event, int16_t y_offset);   /* ROM 0x43188 */
void     player_chain_extents(const OwnerState *o, int16_t *ahead, int16_t *behind);  /* ROM 0x77CA8 */
void     player_event_zone_update(OwnerState *o, unsigned event);              /* ROM 0x422D8 */
void     objscripts_register_player_crouch(void);
void     objscripts_register_player_run(void);
int      player_wall_ahead(const OwnerState *o, int16_t dist);                 /* ROM 0x42FF6 */
void     player_add_slope_vertical_velocity(OwnerState *o, int16_t speed);     /* ROM 0x374E6 */
void     player_play_state_sound(uint8_t id);                                  /* ROM 0x375EC */
void     player_trigger_probe(OwnerState *o);                                  /* ROM 0x3FC5E */                                          /* ROM 0x39BBA / 0x39DA8 / 0x39E36 */
#endif
