/* Per-type object fields (the original +0xC..+0x1F of the 32-byte slot). Each object type owns one struct; they overlay each other. */
#ifndef OBJECT_DATA_H
#define OBJECT_DATA_H
#include <stdint.h>
#include "core/dlist.h"

/* objtype_sprite_actor (type 7): an animated sprite placed relative to the actor origin. Original offsets in comments. */
typedef struct SpriteActorData {
    int8_t   offset_x;          /* +0xC: signed offset from the actor origin */
    int8_t   offset_y;          /* +0xD */
    uint16_t tile_attr;         /* +0xE: VRAM tile index | palette line bits; 0xFFFF while the actor has no VRAM (off screen) */
    uint32_t anim;              /* +0x10: ROM address of the animation header */
    uint32_t frame_entry;       /* +0x14: ROM address of the current 10-byte frame entry */
    uint16_t frame_request;     /* +0x18: frame the game logic wants (written by scripts) */
    uint16_t frame_current;     /* +0x1A: frame shown; 0x8000 forces a reload */
    uint8_t  timer;             /* +0x1C: frames left of the current frame (0 = holds) */
    uint8_t  timer_bias;        /* +0x1D: added to every frame duration */
    uint8_t  flags;             /* +0x1E: bit 0 = hold last frame, bit 1 = palette acquired */
    uint8_t  event_bit;         /* +0x1F: owner event raised when the animation ends (negative = none) */
} SpriteActorData;

enum { SPRITE_ACTOR_HOLD = 0x01, SPRITE_ACTOR_PALETTE = 0x02 };

/* objtype_timer_trigger (type 5): raises an owner event when its countdown expires; optionally repeats. */
typedef struct TimerTriggerData {
    uint32_t period;            /* +0xC: frames between triggers */
    int32_t  timer;             /* +0x10: frames left (fires when it goes negative) */
    uint8_t  repeat;            /* +0x14 */
    uint8_t  event_bit;         /* +0x15: owner event number (negative = none) */
} TimerTriggerData;

/* objtype_random_timer_trigger (type 12): like the timer trigger, the period is drawn from [min, max) after every expiry. */
typedef struct RandomTimerData {
    int16_t  min_frames;        /* +0xC */
    int16_t  max_frames;        /* +0xE */
    int16_t  timer;             /* +0x10 */
    uint8_t  repeat;            /* +0x12 */
    uint8_t  event_bit;         /* +0x13 */
} RandomTimerData;

/* objtype_view_region_gate (type 9): runs a child list only while the camera is inside a rectangle (and one more pass after it leaves). */
struct Object;
typedef struct ViewRegionGateData {
    int16_t  x_max, y_max;      /* +0xC, +0xE: the camera must be below these ... */
    int16_t  x_min, y_min;      /* +0x10, +0x12: ... and above these */
    struct Object *children;    /* +0x14: head of the gated list */
    uint8_t  drew;              /* +0x18: low byte of the sprite actor count of the last pass (non-zero = children are visible) */
    uint8_t  pending;           /* +0x19: run the children once more even though outside */
} ViewRegionGateData;

/* objtype_spawn_group (type 1) and objtype_spawn_group_child (type 2): an object that runs a controller script, a state script and two
 * lists of sub-objects. A spawn_group additionally owns an actor state block (the entity: collision group, position, velocity ...). */
struct OwnerState;
typedef struct ContainerData {
    uint32_t ctrl;              /* +0xC: ROM address of the controller code (inline in the template at +0x18), run every frame first */
    uint32_t script;            /* +0x10: ROM address of the per-frame state script (replaced by the scripts themselves = state machine) */
    struct Object *list_a;      /* +0x14: first sub-object list */
    struct Object *list_b;      /* +0x18: second sub-object list */
    struct OwnerState *actor;   /* +0x1C: the actor state block (spawn_group only) */
} ContainerData;

/* objtype_moving_surface (3) / objtype_moving_surface_b (10): the surface this object keeps in step with the actor origin. */
struct Surface;
typedef struct SurfaceObjectData { struct Surface *surface; } SurfaceObjectData;   /* +0xC */

/* objtype_dynamic_box_object (11): a box definition that follows the actor origin, registered in the dynamic box list. */
typedef struct DynamicBoxData {
    DListNode node;             /* +0xC: link in collision_dynamic_box_list */
    int16_t   x, y;             /* +0x10, +0x12: actor origin of the last update */
    uint16_t  box[6];           /* +0x14: 12 bytes of box definition copied from the template (+0xC) */
} DynamicBoxData;

typedef union ObjectData {
    uint8_t         raw[0x14];
    SpriteActorData sprite_actor;
    ContainerData    container;
    SurfaceObjectData surface;
    DynamicBoxData   dynamic_box;
    TimerTriggerData timer_trigger;
    RandomTimerData  random_timer;
    ViewRegionGateData view_gate;
    /* further per-type structs are added here as the object types are ported */
} ObjectData;
#endif
