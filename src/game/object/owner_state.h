/* The actor state block ("a1" in the 68000 code, 0x80 bytes): the shared context of the objects of one actor. The world list uses a
 * minimal block at RAM -0x684E (see world.c); every spawn_group object allocates a full one (player, enemies, props). Original offsets in
 * the comments; fields whose purpose is not known yet keep a neutral name. */
#ifndef OWNER_STATE_H
#define OWNER_STATE_H
#include <stdint.h>
#include "state.h"

struct Object;
typedef struct OwnerState OwnerState;

enum {
    OWNER_INPUT_FORWARD = 0x1000, OWNER_INPUT_BACK = 0x2000, OWNER_INPUT_IDLE = 0x4000, OWNER_INPUT_MASK = 0x0FFF,   /* control word bits of events */
    OWNER_BOX_WORDS     = 14,        /* 0x3E..0x5A: room for four 3-word boxes */
    OWNER_FRAME_CHANGED = 0x80,      /* frame_flags bit set by sprite actors every frame; the low 7 bits mirror the frame number */
    OWNER_CULL_NEVER    = 0x80,      /* cull_flags bit 7: stays active however far from the camera */
    OWNER_CULL_WIDE     = 0x40,      /* bit 6: wider horizontal active window */
    OWNER_CULL_TALL     = 0x20       /* bit 5: taller vertical active window */
};

/* Event bits are addressed like the 68000 does it: `bset #n,k(a1)` touches bit n of byte k of the big-endian events long. */
#define OWNER_EVENT_BYTE_BIT(byte, bit) (1u << (24 - 8 * (byte) + (bit)))

struct OwnerState {
    uint32_t events;            /* +0: event bits raised by animations, timers and hits (bset n,(a1)); the low 16 bits also carry the control word (OWNER_INPUT_*) */
    uint16_t base_attr;         /* +4: VDP attribute bits (priority bit 15, flips 11/12) merged into every sprite of the actor */
    uint16_t layer;             /* +6: sprite layer (default 0x80, see sprite_layer_begin) */
    uint16_t group_bit;         /* +8: collision group of this actor as a single bit */
    uint16_t target_groups;     /* +0xA: groups whose actors are tested against this actor's hit boxes */
    uint8_t  cull_flags;        /* +0xC: OWNER_CULL_* */
    OwnerState  *group_next;    /* +0x10: next actor of the same collision group */
    OwnerState **group_link;    /* +0x14: the pointer that points at this actor (list head or previous actor's group_next) */
    const Point16 *anchor;      /* +0x18: origin the position is relative to (camera anchor or a terrain segment) */
    uint32_t ground_ref;        /* +0x1C: what the actor stands on: 0 = nothing, else a ROM slope record address with a tag in the top byte
                                   (0 = level slope, 1 = slope of a moving surface, 2 = grab point of a moving surface, see ground_surface) */
    struct Surface *ground_surface; /* the surface of a tag 2 ground_ref (the original keeps its RAM address in ground_ref) */
    uint8_t     grab_reset_byte;  /* +0x20: cleared when grabbing; no reader found */
    uint8_t     land_event;  /* +0x21: event bit raised on landing (actor definition +6) */
    int32_t  x;                 /* +0x22: position, 16.16 fixed point, relative to the anchor */
    int32_t  y;                 /* +0x26 */
    int32_t  vel_x;             /* +0x2A */
    int32_t  vel_y;             /* +0x2E */
    uint8_t     wall_event;  /* +0x32: event bit raised on touching a wall (actor definition +7) */
    int8_t   hitbox_last;       /* +0x36: index of the last hit box of the current frame (-1 = none) */
    int8_t   hurtbox_last;      /* +0x37: same for hurt boxes */
    uint8_t  hit_event;         /* +0x38: event bit raised in this actor when its hurt boxes touch an actor's hit box (negative = none) */
    uint32_t hit_response;      /* +0x3A: ROM address of the script run when another actor's hurt box touches this actor's hit boxes */
    uint16_t boxes[OWNER_BOX_WORDS]; /* +0x3E: hit boxes then hurt boxes, 3 words each: x, y, size (hurt box size word is negated) */
    uint16_t initial_frame;     /* +0x5A: animation frame the next spawned sprite actor starts with (consumed by its init) */
    struct Object *actor;       /* +0x5C: the sprite actor spawned for this owner */
    uint8_t  state_id;          /* +0x5E: player state number (set by the state's init script)  */
    uint8_t  character_id;      /* +0x5F: which character this actor is (compared with player_character_id by pad_input_source) */
    uint8_t  input_locked;      /* +0x60: non-zero = ignore the pad */
    uint8_t  frame_flags;       /* +0x61: current frame number | OWNER_FRAME_CHANGED */
    uint16_t    work_0;  /* +0x62: working word of the actor's own scripts */
    uint16_t    work_1;  /* +0x64: working word of the actor's own scripts */
    uint16_t    work_2;  /* +0x66: working word of the actor's own scripts */
    uint16_t    work_3;  /* +0x68: working word of the actor's own scripts */
    struct Object *scratch_obj; /* +0x64 (long) in the story scripts: a sub-object kept by a script */
    /* floating log (level 1) variables: ROM offsets +0x62.. of the log's actor block */
    uint8_t  log_moving_right, log_moving_left;  /* +0x62 / +0x63 */
    int32_t  log_last_velocity;                  /* +0x64 */
    struct Object *log_sprite;                   /* +0x68: the boulder sprite actor the roll frame is written to */
    uint16_t log_frames;                         /* +0x6C: animation frames of the boulder */
    int32_t  log_travel;                         /* +0x6E: distance rolled, 16.16 */
    int16_t  log_limit_left, log_limit_right;    /* +0x72 / +0x74 */
    int16_t  log_saved_left, log_saved_right;    /* +0x76 / +0x78 */
    int32_t     roll_velocity;  /* +0x68: signed long whose direction stops one side of the boulder */
    uint8_t     hits_left;  /* +0x62: hits the leaf platform still takes */
    uint32_t block_line;                         /* +0x6C (pushable block 0x4486A): ROM address of the trigger line it stands on */
    /* +0x7A..+0x7D */
    uint8_t     log_behind_scenery;  /* +0x7A: the log is drawn behind the foreground under the cliff */
    uint8_t     log_saved_character;
    uint8_t     log_riding;
    uint8_t     log_character;
    /* parameters the level content spawn routines store in the actor block (ROM offsets in the names) */
    uint32_t    spawn_list_a;  /* +0x62: ROM list given to the spawn routine */
    uint32_t    spawn_list_b;  /* +0x6E: ROM list given to the spawn routine */
    uint16_t    spawn_param;  /* +0x72: word parameter of the level spawn routines */
    void        *keep_meeko_task;  /* +0x6E: frame task that keeps Meeko in place */
    struct Object *driver_sprite;  /* +0x6A: sprite whose frame drives the swarm */
    struct OwnerState *parent_actor;  /* +0x6A: actor this one belongs to */
    struct Object *kept_sprite;  /* +0x72: sprite a script watches (deer rearing up) */
    uint16_t    water_level;  /* +0x70: second log: height of the water line that floats it */
    uint8_t     *heap_list;  /* +0x6C: heap copy of a ROM list */
    struct OwnerState *watched_actor;  /* +0x6C: actor whose footing the unused bush plank watches */
    int16_t    *shower_countdown;                /* +0x64 (long): the tree countdown of a twig bundle (ROM 0x47968) */
    struct OwnerState *chase_target;             /* +0x62 (long): the actor a beehive's bees chase (ROM 0x45B5C) */
    uint8_t  reserved[0x38];    /* the rest of the block: flags (+0x5F character id, +0x60) ... named as the code is ported */
    uint8_t  in_group;          /* C only: linked into a collision group list (the original relies on stale pointers instead) */
};
#endif
