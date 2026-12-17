/* Free sprites: a sprite animation driven by a frame task instead of an object (ROM 0x327AA sprite_task_spawn, 0x32842 update,
 * 0x32B34 off-screen state). Used by screens without actors (story, intro). Position is in world pixels, minus the camera. */
#ifndef SPRITE_TASK_H
#define SPRITE_TASK_H
#include <stdint.h>
#include "core/frame_task.h"
#include "object/object_data.h"

enum {
    SPRITE_TASK_LOOP = 0x20,        /* flags bit 5: restart when the animation ends (otherwise the task ends) */
    SPRITE_TASK_PERSIST = 0x40,     /* bit 6: stays alive (and spawns) while off screen */
    SPRITE_TASK_WRAP = 0x80,        /* bit 7: restart from frame 0 after the last frame (clear: hold the last frame) */
    SPRITE_TASK_FINISHED = 0x10,    /* set by the task when the last frame ended */
    SPRITE_TASK_OFFSCREEN = 0x04
};

typedef struct SpriteTask {
    FrameTask base;
    int16_t   x, y;                 /* +0, +2 */
    uint16_t  layer;                /* +4 */
    SpriteActorData sa;             /* +0xC..: the same fields as a sprite actor; sa.event_bit holds the flag bits (+0x1F) */
    void    (*update)(struct SpriteTask *s);   /* +6: the spawner's per frame callback, run before the animation (0 = none) */
    struct {                        /* the animals that hop along a path (ROM 0x5B2C8), their fields at +0x20.. */
        uint32_t path;
        uint16_t index, countdown;
        int32_t  x, y, vy;
        int16_t  dx;
    } hop;
} SpriteTask;

/* anim = ROM animation, attr = flag byte | tile attribute bits 0x9800 (flip), layer = sprite layer. Returns NULL when the sprite is not
 * persistent and outside the camera view. */
SpriteTask *sprite_task_spawn(uint32_t anim, int16_t x, int16_t y, uint16_t attr, uint16_t layer);
void sprite_task_set_animation(SpriteTask *s, uint32_t anim);   /* ROM 0x32BBC */
#endif
