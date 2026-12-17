/* Meeko, the second playable character (ROM 0x56A9A spawn, state templates 0x56B02..0x5AD20). Names: meeko_* */
#ifndef MEEKO_H
#define MEEKO_H
#include <stdint.h>
#include "object/object.h"

typedef struct MeekoVars {
    uint32_t climb_list;     /* -0x6C9C: ROM list of climbable trunks (14-byte entries), set by meeko_spawn (ROM 0x42A36) */
    uint32_t wall_list;      /* -0x6C98: ROM list of walls Meeko can jump from */
    uint8_t     first_climb_passed;  /* -0x6CEA: Pocahontas got past x 0x740 of level 1 */
    uint8_t     first_hint_armed;  /* -0x6BB4: the first hint's timer was started */
    uint8_t     appear_pending;  /* -0x6CF3: Meeko is to be placed at his tree */
    uint8_t     not_in_level;  /* -0x6CF2: set by the levels that start without Meeko */
    uint16_t    in_play;  /* -0x6B58: 1 while Meeko is in play, 0 after switching back */
    uint32_t next_state_tpl; /* -0x6B6A: template the controller switches to when event bit 7 is raised */
    uint32_t found_climb;    /* -0x6C94: the climb list entry found by meeko_find_climbables */
    uint32_t found_wall;     /* -0x6C90: the wall list entry found */
    uint16_t    idle_sound_timer;  /* -0x6B56: frames until Meeko's next idle sound */
    Object  *sprite;         /* -0x6B74: sprite actor of the current state (read for its frame request) */
    OwnerState *touched;     /* -0x6B7C: actor Meeko is pushing (a floating log) */
    OwnerState *talk_actor;  /* -0x6B64 */
    uint32_t ground_below;   /* -0x6B74 in the jump states: slope record found below */
    uint32_t    trigger_line;  /* -0x6B74: ROM/arena address of the trigger line the player is on (0 = none) */
    uint32_t target;         /* -0x6B60: the rectangle of gs.death_zone_list Meeko is in (set by meeko_acquire_target) */
    uint8_t  target_found;   /* -0x6B66 */
    int32_t     carry_brake;  /* -0x6B5C: how much the carrier's fall is braked per frame after the grab */
    uint16_t    previous_x;  /* -0x6C8C: actor origin x of the previous frame */
} MeekoVars;
extern MeekoVars meeko;

/* ROM 0x56A9A: creates Meeko with the climb and wall lists of the level, at (x, y); attr bits are or'ed into the actor attributes */
Object *meeko_spawn(uint32_t climb_list, uint32_t wall_list, int16_t x, int16_t y, uint16_t attr);
void    meeko_climb_range_check(OwnerState *o);   /* ROM 0x42BA0 */
void    meeko_find_climbables(OwnerState *o);   /* ROM 0x42A44 */
void    meeko_face_velocity(OwnerState *o);     /* the horizontal flip follows the sign of vel_x (kept when it is 0) */
void    meeko_pad_approach(OwnerState *o, int32_t step, int32_t speed);   /* vel_x approaches +-speed (control word bits 0x1000 / 0x2000) or 0, mirrored when flipped */
void    meeko_snap_to_climb(OwnerState *o);     /* when a climb entry was found: stands on its x, zero velocity, actor origin follows */
void    meeko_floor_line(OwnerState *o);        /* ROM 0x58DC2 */
void    meeko_acquire_target(OwnerState *o);    /* ROM 0x5AC44 */
void    meeko_move_hull(OwnerState *o);       /* ROM 0x56AF2: moves him with his box */
void    meeko_step(OwnerState *o);              /* ROM 0x5B218: position += velocity, origin follows */
void    objscripts_register_meeko(void);
void    objscripts_register_meeko_states(void);   /* meeko_states.c */
#endif
