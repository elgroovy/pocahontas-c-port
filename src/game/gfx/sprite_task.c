#include "gfx/sprite_task.h"
#include "gfx/sprite.h"
#include "object/anim.h"
#include "game.h"

enum { PRIORITY = 0x8000, FRAME_NONE = 0xFFFF, FRAME_OTHER = 0xFFFE, TILE_MASK = 0x7FF, ATTR_FLIP_BITS = 0x9800, ATTR_KEEP = 0x67FF, PALETTE_BITS = 0x6000,
       HFLIP = 0x800, VFLIP = 0x1000, SCREEN_BIAS = 0x80 };

static void task_update(FrameTask *t);
static void task_offscreen(FrameTask *t);

/* ROM 0x32AE6: test: inside the animation's visibility box */
static int in_box(const SpriteTask *s) {
    int16_t dx = (int16_t)(s->x - gs.camera_x), dy = (int16_t)(s->y - gs.camera_y);
    return dx > (int16_t)rom16(s->sa.anim + ANIM_BOX_X0) && dx < (int16_t)rom16(s->sa.anim + ANIM_BOX_X1) &&
           dy > (int16_t)rom16(s->sa.anim + ANIM_BOX_Y0) && dy < (int16_t)rom16(s->sa.anim + ANIM_BOX_Y1);
}

/* ROM 0x327AA */
SpriteTask *sprite_task_spawn(uint32_t anim, int16_t x, int16_t y, uint16_t attr, uint16_t layer) {
    SpriteTask *s; uint8_t f;
    if (!(attr & SPRITE_TASK_PERSIST)) {
        int16_t dx = (int16_t)(x - gs.camera_x), dy = (int16_t)(y - gs.camera_y);
        if (!(dx > (int16_t)rom16(anim + ANIM_BOX_X0) && dx < (int16_t)rom16(anim + ANIM_BOX_X1) &&
              dy > (int16_t)rom16(anim + ANIM_BOX_Y0) && dy < (int16_t)rom16(anim + ANIM_BOX_Y1))) return NULL;
    }
    s = (SpriteTask *)frame_task_register(sizeof *s, PRIORITY, task_update);
    if (!s) return NULL;
    s->x = x; s->y = y; s->layer = layer; s->update = 0;
    s->sa.anim = anim; s->sa.event_bit = (uint8_t)attr; s->sa.timer = 1; s->sa.timer_bias = 0; s->sa.flags = 0;
    s->sa.frame_request = FRAME_NONE; s->sa.frame_current = FRAME_OTHER;
    s->sa.tile_attr = (uint16_t)((attr & ATTR_FLIP_BITS) | anim_resources_acquire(anim, &f));
    s->sa.flags = f;
    return s;
}

/* frees VRAM and palette */
static void release(SpriteTask *s) {
    uint16_t keep = (uint16_t)(s->sa.tile_attr & ATTR_FLIP_BITS);
    s->sa.tile_attr |= ATTR_FLIP_BITS;                                    /* the original sets the bits so the release sees a valid block */
    anim_resources_release(&s->sa);
    s->sa.tile_attr = (uint16_t)((s->sa.tile_attr & ATTR_KEEP) | keep);
}

/* releases resources and ends the task */
static void end_task(SpriteTask *s) {
    if (s->sa.anim) release(s);
    frame_task_unregister(&s->base);
}

/* ROM 0x32C6C */
static void emit(SpriteTask *s) {
    uint32_t entry = s->sa.frame_entry; uint16_t attr = s->sa.tile_attr; int16_t px, py;
    if (rom8(entry) & ANIM_ENTRY_FLIP) attr ^= HFLIP;
    px = (int16_t)(s->x + s->sa.offset_x); py = (int16_t)(s->y + s->sa.offset_y);
    { int8_t ex = (int8_t)rom8(entry + ANIM_ENTRY_OFFSET_X), ey = (int8_t)rom8(entry + ANIM_ENTRY_OFFSET_Y);
      px = (int16_t)((attr & HFLIP) ? px - ex : px + ex); py = (int16_t)((attr & VFLIP) ? py - ey : py + ey); }
    px = (int16_t)(px + SCREEN_BIAS - gs.camera_x); py = (int16_t)(py + SCREEN_BIAS - gs.camera_y);
    sprite_emit_parts(rom32(entry) & 0xFFFFFF, px, py, attr);
}

/* transfers the frame's tiles */
static void upload(SpriteTask *s) {
    if ((s->sa.tile_attr & TILE_MASK) == TILE_MASK) return;                /* no VRAM */
    anim_frame_upload(s->sa.frame_entry, s->sa.tile_attr & TILE_MASK);
}

/* ROM 0x32976: show frame f (skipping jump entries) and load its duration */
static void show_frame(SpriteTask *s, unsigned f) {
    unsigned frames = rom16(s->sa.anim);
    for (;;) {
        uint32_t e = anim_entry_addr(s->sa.anim, f);
        s->sa.frame_request = s->sa.frame_current = (uint16_t)f;
        if ((rom8(e) & ANIM_DURATION_MASK) != ANIM_DURATION_JUMP) { s->sa.frame_entry = e; break; }
        f = f + 1 < frames ? f + 1 : 0;
    }
    s->sa.timer = (uint8_t)((rom8(s->sa.frame_entry) & ANIM_DURATION_MASK) + s->sa.timer_bias);
    upload(s);
}

/* ROM 0x32AE6: outside the view */
static void leave_view(SpriteTask *s) {
    uint16_t keep;
    if (!(s->sa.event_bit & SPRITE_TASK_PERSIST)) { end_task(s); return; }
    keep = (uint16_t)(s->sa.tile_attr & ATTR_FLIP_BITS);
    s->sa.tile_attr |= ATTR_FLIP_BITS;
    anim_resources_release(&s->sa);
    s->sa.tile_attr = (uint16_t)((s->sa.tile_attr & ATTR_KEEP) | keep);
    s->base.fn = task_offscreen;
}

/* ROM 0x32BBC: gives a sprite task another animation, from its first frame */
void sprite_task_set_animation(SpriteTask *s, uint32_t anim) {
    uint8_t f;
    if (s->sa.anim) release(s);
    s->sa.anim = anim;
    s->sa.frame_request = FRAME_NONE;
    s->sa.timer = (uint8_t)((rom8(anim_entry_addr(anim, 0)) & ANIM_DURATION_MASK) + 1);
    s->sa.frame_entry = anim_entry_addr(anim, 0);
    s->sa.tile_attr = (uint16_t)((s->sa.tile_attr & ATTR_FLIP_BITS) | anim_resources_acquire(anim, &f));
    s->sa.flags = f;
}

/* ROM 0x32842 */
static void task_update(FrameTask *t) {
    SpriteTask *s = (SpriteTask *)t; unsigned frames;
    if (gs.engine_paused) return;
    sprite_layer_begin(s->layer);
    s->sa.event_bit &= (uint8_t)~SPRITE_TASK_OFFSCREEN;
    if (s->update) s->update(s);
    if (!s->sa.anim) return;
    frames = rom16(s->sa.anim);
    if (s->sa.frame_request != s->sa.frame_current) {                       /* a new frame was requested: no timer reload */
        unsigned f = (int16_t)s->sa.frame_request < 0 ? 0 : s->sa.frame_request;
        s->sa.frame_request = s->sa.frame_current = (uint16_t)f;
        s->sa.frame_entry = anim_entry_addr(s->sa.anim, f);
        upload(s);
    } else if (s->sa.timer && --s->sa.timer == 0) {
        unsigned next = (unsigned)s->sa.frame_request + 1;
        if (next < frames) show_frame(s, next);
        else {
            s->sa.event_bit |= SPRITE_TASK_FINISHED;
            next = (s->sa.event_bit & SPRITE_TASK_WRAP) ? 0 : frames - 1;
            if (!(s->sa.event_bit & SPRITE_TASK_LOOP)) { end_task(s); return; }
            show_frame(s, next);
        }
    }
    if (gs.actor_palette_refresh) {                                         /* ROM 0x328C8 */
        uint8_t f; uint16_t line = anim_palette_acquire(s->sa.anim, &f);
        s->sa.flags = (uint8_t)((s->sa.flags & ~SPRITE_ACTOR_PALETTE) | f);
        s->sa.tile_attr = (uint16_t)((s->sa.tile_attr & 0x9FFF) | (line & PALETTE_BITS));
    }
    if (!in_box(s) || (s->sa.tile_attr & TILE_MASK) == TILE_MASK) { leave_view(s); return; }
    emit(s);
}

/* ROM 0x32B34: waits outside the view until it comes back */
static void task_offscreen(FrameTask *t) {
    SpriteTask *s = (SpriteTask *)t;
    s->sa.event_bit |= SPRITE_TASK_OFFSCREEN;
    if (!in_box(s) || !s->sa.anim) return;
    t->fn = task_update;
    if ((s->sa.tile_attr & TILE_MASK) == TILE_MASK) {
        uint8_t f; uint16_t a = anim_resources_acquire(s->sa.anim, &f);
        s->sa.flags = f;
        s->sa.tile_attr = (uint16_t)((s->sa.tile_attr & ATTR_FLIP_BITS) | a);
    }
    s->sa.frame_current = FRAME_NONE;
}
