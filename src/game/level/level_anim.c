/* Animated tiles and colour cycles. Both work only while their piece of scenery is streamed in (the in-view bytes at -0x7C62). */
#include "level/level_anim.h"
#include "level/tile_stream.h"
#include "level/level.h"
#include "core/frame_task.h"
#include "gfx/dma.h"
#include "gfx/fade.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    ANIM_PRIORITY = 0x8000, ANIM_MAX = 16, ANIM_ENTRY = 0xA, SOUND_PRIORITY = 0x4000,
    WATERFALL_SOURCE = 0x23, FALLS_SOURCE = 0x0D, ROM_REGION_WITH_CYCLE = 0xBF574, ACTIVATION_HOLD = 0xA,
    LINE_MASK = 0x60, OFFSET_MASK = 0x1E, SOUND_WATER = 0x2C
};

/* one animated source: {descriptor {tile data, bytes per frame, frames}, source, byte offset in it, delay, first delay} */
typedef struct TileAnim { uint32_t data; uint16_t bytes, frames, source, offset, frame; uint8_t reload, delay; } TileAnim;
typedef struct TileAnimTask { FrameTask base; unsigned count; TileAnim list[ANIM_MAX]; } TileAnimTask;

/* ROM 0x2808 */
static void tile_anim_task(FrameTask *task) {
    TileAnimTask *t = (TileAnimTask *)task; unsigned i;
    if (gs.engine_paused) return;
    for (i = 0; i < t->count; i++) {
        TileAnim *a = &t->list[i];
        if (!tile_stream_in_view(a->source)) { a->delay = 0; continue; }
        if ((int8_t)--a->delay >= 0) continue;
        a->delay = a->reload;
        if (++a->frame >= a->frames) a->frame = 0;
        dma_queue_add_bytes(DMA_VRAM, (uint16_t)(tile_stream_dest(a->source) + a->offset), g_rom + a->data + (uint32_t)a->frame * a->bytes, a->bytes / 2);
    }
}

/* ROM 0x27BC */
void tile_animations_start(uint32_t list) {
    TileAnimTask *t; uint32_t p;
    if (rom32(list) & 0x80000000u) return;
    t = (TileAnimTask *)frame_task_register(sizeof *t, ANIM_PRIORITY, tile_anim_task);
    if (!t) return;
    for (p = list; !(rom32(p) & 0x80000000u) && t->count < ANIM_MAX; p += ANIM_ENTRY) {
        TileAnim *a = &t->list[t->count++];
        uint32_t d = rom32(p);
        a->data = rom32(d); a->bytes = rom16(d + 4); a->frames = rom16(d + 6);
        a->source = rom16(p + 4); a->offset = rom16(p + 6); a->reload = rom8(p + 8); a->delay = rom8(p + 9);
    }
}

/* the colour offset moved to the palette line the source was given */
static void use_line(uint16_t *first, uint16_t line_bits) { *first = (uint16_t)((((*first * 2) & OFFSET_MASK) | ((line_bits >> 8) & LINE_MASK)) / 2); }

/* ROM 0x7856 / 0x786C (and 0x78F0 / 0x7906 for the other source): cycles while the source is in view */
static int source_gate(unsigned source, uint8_t *active, uint16_t *first, uint16_t *timer) {
    if (!*active) {
        if (tile_stream_in_view(source)) { *active = 1; *timer = ACTIVATION_HOLD; }
        return 0;
    }
    if (!tile_stream_in_view(source)) { *active = 0; return 0; }
    use_line(first, tile_stream_tile_base(source));
    return 1;
}
static int waterfall_gate(uint8_t *active, uint16_t *first, uint16_t *timer) { return source_gate(WATERFALL_SOURCE, active, first, timer); }
static int falls_gate(uint8_t *active, uint16_t *first, uint16_t *timer) { return source_gate(FALLS_SOURCE, active, first, timer); }
/* ROM 0x7830: cycles in one camera region only */
static int region_gate(uint8_t *active, uint16_t *first, uint16_t *timer) {
    (void)active; (void)timer;
    if (camera_region_record() != ROM_REGION_WITH_CYCLE) return 0;
    use_line(first, camera_palette_line());
    return 1;
}

typedef struct SoundTask { FrameTask base; uint8_t playing; } SoundTask;
/* ROM 0x77BC / 0x77FC (and the sound of 0x7894 / 0x78C0): the water is heard while the camera is by the fall */
static void water_sound_task(FrameTask *task) {
    SoundTask *s = (SoundTask *)task;
    int inside = gs.camera_x > 0x33E && gs.camera_x < 0x48F && gs.camera_y > 0x259 && gs.camera_y < 0x3A3;
    if (inside && !s->playing) { s->playing = 1; if (gs.sfx_enabled) audio_effect_play(SOUND_WATER); }
    else if (!inside && s->playing) { s->playing = 0; audio_sound_stop(SOUND_WATER); }
}

/* ROM 0x773C */
void level1_palette_cycles_start(void) {
    fade_start_gated(FADE_ROTATE_LEFT, 0x02, 4, 5, waterfall_gate);
    fade_start_gated(FADE_ROTATE_RIGHT, 0x16, 5, 4, waterfall_gate);
    fade_start_gated(FADE_ROTATE_RIGHT, 0x0C, 5, 3, waterfall_gate);
    fade_start_gated(FADE_ROTATE_RIGHT, 0x18, 4, 8, region_gate);
    fade_start_gated(FADE_ROTATE_RIGHT, 0x18, 4, 7, falls_gate);
    frame_task_register(sizeof(SoundTask), SOUND_PRIORITY, water_sound_task);
}
