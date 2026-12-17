/* Insects and random area effects. */
#include "gfx/critters.h"
#include "gfx/flowers.h"
#include "gfx/sprite.h"
#include "gfx/sprite_task.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "game.h"

enum {
    ROM_SINE = 0xBD0AE, ROM_INSECT_TILES = 0x33152, INSECT_TILE_BYTES = 0x60, INSECT_MAX = 4, INSECT_PRIORITY = 0x8000,
    INSECT_SPAWN_RANGE = 0x96, INSECT_SPAWN_ROLL = 0x4B, NONE = 0xFFFF,
    ROM_EFFECT_LISTS = 0x55198, ROM_ANIM_EFFECT = 0x288C82, EFFECT_PRIORITY = 0x8000, EFFECT_LAYER = 0x40, EFFECT_RECORD = 0xA,
    EFFECT_CHANCE = 0x3C, EFFECT_ATTR = 0x8000,
    ROM_ANIM_HOP = 0x288E0A, ROM_ANIM_IDLE_A = 0x288E70, ROM_ANIM_IDLE_B = 0x28930E, ROM_ANIM_TURN = 0x2891D2,
    ROM_HOP_SPEEDS = 0x5B428, HOP_ATTR = 0x60, HOP_LAYER = 0x40, HOP_PATH_LAYER = 0xA, HOP_FRAMES = 0x24, HOP_CHOICES = 8
};

typedef enum { INSECT_CHOOSE, INSECT_FLY, INSECT_SIT } InsectState;
typedef struct Insect {
    int32_t x, y, vx, vy;
    uint16_t angle, timer;
    uint8_t delay, frame, visiting;
    InsectState state;
} Insect;
typedef struct InsectTask { FrameTask base; uint16_t used, tiles; Insect list[INSECT_MAX]; } InsectTask;

/* ROM 0x32F62: draws one insect; returns 0 when it has left the screen (or there is no room for the tiles) */
static int insect_draw(InsectTask *t, Insect *in, int16_t wobble, uint16_t attr) {
    int16_t y = (int16_t)(wobble + (int16_t)(in->y >> 16) - gs.camera_y), x;
    if (y <= -8 || y >= 0xE0) return 0;
    x = (int16_t)((int16_t)(in->x >> 16) - gs.camera_x);
    if (x <= -8 || x >= 0x140) return 0;
    if (t->tiles == NONE) {                                             /* ROM 0x32FDA */
        int32_t at = vram_block_alloc(INSECT_TILE_BYTES);
        if (at == VRAM_NONE) return 0;
        dma_queue_add_bytes(DMA_VRAM, (uint16_t)at, g_rom + ROM_INSECT_TILES, INSECT_TILE_BYTES / 2);
        t->tiles = (uint16_t)(at >> 5);
    }
    sprite_entry_append((uint16_t)(y + 0x80), 0, (uint16_t)(attr + (t->tiles | gs.hud_palette)), (uint16_t)(x + 0x80));
    return 1;
}

/* ROM 0x32DDC..0x32EF0: next move: an open flower or some point around the screen */
static void insect_choose(Insect *in) {
    const Point16 *open; unsigned n;
    if (in->visiting) { in->visiting = 0; in->state = INSECT_SIT; in->timer = 0x64; return; }
    open = flowers_open_list(&n);
    for (;;) {
        Point16 p = { 0, 0 };
        int32_t speed, time, other; int16_t dx, dy, major, minor, target_y; int swapped;
        if (!n || random_below(0x12) < 0xA) {
            p.x = (int16_t)(random_below(0x280) - 0xA0);
            p.y = (int16_t)random_below(0xE0);
            in->visiting = 0;
        } else {
            uint16_t r = random_below((uint16_t)(n + 2));
            if (r < n) p = open[r];
            else if (r == n) { p.x = -1; p.y = -1; }                                        /* the list's terminator */
            in->visiting = 0xFF;
        }
        speed = random_below(0x80) + 0x40;
        target_y = (int16_t)(p.y + gs.camera_y - 4);
        if (target_y > (int16_t)gs.water_line) target_y = (int16_t)(gs.water_line - 0x80);
        dx = (int16_t)(p.x + gs.camera_x - (int16_t)(in->x >> 16));
        dy = (int16_t)(target_y - (int16_t)(in->y >> 16));
        swapped = !(dy <= dx);
        major = swapped ? dy : dx; minor = swapped ? dx : dy;
        if (!major) continue;
        if (major < 0) speed = -speed;
        time = (int16_t)(((int32_t)major * 256) / speed);
        if (time <= 10) continue;
        other = (int16_t)(((int32_t)minor * (int16_t)speed) / major);
        speed *= 256; other *= 256;
        in->timer = (uint16_t)time;
        in->vx = swapped ? other : speed;
        in->vy = swapped ? speed : other;
        in->state = INSECT_FLY;
        return;
    }
}

/* one insect's frame; returns 0 when it is gone */
static int insect_update(InsectTask *t, Insect *in) {
    int16_t wobble; uint16_t attr;
    if (in->state == INSECT_CHOOSE) insect_choose(in);
    else if (in->state == INSECT_FLY && --in->timer == 0) { in->state = INSECT_CHOOSE; insect_choose(in); }
    if (in->state == INSECT_SIT) {                                                          /* ROM 0x33128 */
        int alive = insect_draw(t, in, 0, (uint16_t)(in->vx < 0 ? 0x800 : 0));
        if (--in->timer == 0) in->state = INSECT_CHOOSE;
        return alive;
    }
    attr = (uint16_t)(in->vx < 0 ? 0x8800 : 0x8000);                                        /* ROM 0x32EF8 */
    in->x += in->vx; in->y += in->vy;
    in->angle = (uint16_t)(in->angle + 0x28);
    wobble = (int16_t)((int16_t)rom16(ROM_SINE + (in->angle & 0x7FE)) >> 12);
    if (--in->delay == 0) {
        in->delay = (uint8_t)(3 - (wobble >> 2));
        if (++in->frame >= 4) in->frame = 0;
    }
    return insect_draw(t, in, wobble, (uint16_t)(attr | (in->frame == 3 ? 1 : in->frame)));
}

/* ROM 0x32D18 */
static void insect_task(FrameTask *task) {
    InsectTask *t = (InsectTask *)task; unsigned i; int drawn = 0;
    if (gs.engine_paused) return;
    if (random_below(INSECT_SPAWN_RANGE) == INSECT_SPAWN_ROLL && t->used != 0xF) {
        for (i = 0; i < INSECT_MAX && (t->used & (1u << i)); i++) { }
        if (i < INSECT_MAX) {
            Insect *in = &t->list[i];
            int16_t x = (int16_t)((random_below(2) == 0 ? 0x138 : 0) + gs.camera_x), y = (int16_t)(gs.camera_y + 0xA0);
            if (y < (int16_t)gs.water_line) {
                t->used |= (uint16_t)(1u << i);
                in->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)in->x & 0xFFFF));
                in->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)in->y & 0xFFFF));
                in->delay = 1; in->state = INSECT_CHOOSE;
            }
        }
    }
    for (i = 0; i < INSECT_MAX; i++) {
        if (!(t->used & (1u << i))) continue;
        if (insect_update(t, &t->list[i])) drawn = 1;
        else t->used &= (uint16_t)~(1u << i);
    }
    if (!drawn && t->tiles != NONE) { vram_block_free((uint16_t)(t->tiles << 5)); t->tiles = NONE; }
}

/* ROM 0x32CF0 */
void level_insects_start(void) {
    InsectTask *t = (InsectTask *)frame_task_register(sizeof *t, INSECT_PRIORITY, insect_task);
    if (t) t->tiles = NONE;
}

typedef struct EffectTask { FrameTask base; uint16_t total; uint32_t list; } EffectTask;

/* ROM 0x551D2: now and then an effect in one of the areas {x, y, width, height, weight}, chosen by weight */
static void effect_task(FrameTask *task) {
    EffectTask *t = (EffectTask *)task; uint32_t a; int16_t r, x, y; uint16_t attr = EFFECT_ATTR, across;
    if (gs.engine_paused || random_below(EFFECT_CHANCE) != EFFECT_CHANCE - 1) return;
    r = (int16_t)random_below(t->total);
    for (a = t->list;; a += EFFECT_RECORD) {
        r = (int16_t)(r - rom16(a + 8));
        if (r < 0) break;
    }
    if (r & 1) attr ^= 0x800;
    across = random_below(rom16(a + 4));
    y = (int16_t)(random_below(rom16(a + 6)) + rom16(a + 2));
    x = (int16_t)(across + rom16(a));
    sprite_task_spawn(ROM_ANIM_EFFECT, x, y, attr, EFFECT_LAYER);
}

/* ROM 0x55176 */
void level_random_effects_start(void) {
    uint32_t list = rom32(ROM_EFFECT_LISTS + gs.level_number * 4u), a; uint16_t total = 0; EffectTask *t;
    if (!list) return;
    for (a = list; !(rom16(a) & 0x8000); a += EFFECT_RECORD) total = (uint16_t)(total + rom16(a + 8));
    t = (EffectTask *)frame_task_register(sizeof *t, EFFECT_PRIORITY, effect_task);
    if (t) { t->total = (uint16_t)(total - 1); t->list = list; }
}

static void hop_update(SpriteTask *s);
static void hop_wait(SpriteTask *s);

/* switches animation and the callback that follows it */
static void hop_play(SpriteTask *s, uint32_t anim, void (*next)(SpriteTask *)) {
    s->update = next;
    sprite_task_set_animation(s, anim);
    s->sa.event_bit &= (uint8_t)~SPRITE_TASK_FINISHED;
}

/* ROM 0x5B322: starts the hop to the next point of the path (x, y words, a negative word wraps), turning around first when it lies behind */
static void hop_start(SpriteTask *s) {
    uint32_t path = s->hop.path; uint16_t at = s->hop.index, next = (uint16_t)(at + 4);
    int16_t x, y, dx, dy;
    s->sa.frame_request = 0xFFFF;
    s->sa.timer = 1;
    x = (int16_t)rom16(path + at); y = (int16_t)rom16(path + at + 2);
    if (rom16(path + next) & 0x8000) next = 0;
    s->hop.x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)s->hop.x & 0xFFFF));
    s->hop.y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)s->hop.y & 0xFFFF));
    dx = (int16_t)(rom16(path + next) - x); dy = (int16_t)(rom16(path + next + 2) - y);
    if ((dx >= 0) != (s->hop.dx >= 0)) {                                    /* ROM 0x5B3A4 */
        s->hop.dx = dx;
        hop_play(s, ROM_ANIM_TURN, hop_wait);
        return;
    }
    s->hop.index = next;
    s->hop.vy = (int32_t)(int16_t)(((int32_t)dy * 256) / HOP_FRAMES) * 256;
    s->hop.dx = dx;
    s->sa.tile_attr &= (uint16_t)~0x800;
    if (dx >= 0) s->sa.tile_attr |= 0x800;
    s->hop.countdown = HOP_FRAMES;
}

/* ROM 0x5B484, 0x5B306: hops again once the idle or turn animation has ended */
static void hop_wait(SpriteTask *s) {
    if (!(s->sa.event_bit & SPRITE_TASK_FINISHED)) return;
    s->update = hop_update;
    sprite_task_set_animation(s, ROM_ANIM_HOP);
    hop_start(s);
}

/* ROM 0x5B3CC: in the air, the speed follows the animation frame; after landing it may stop to look around */
static void hop_update(SpriteTask *s) {
    int32_t step;
    if (--s->hop.countdown == 0) {
        uint16_t r = random_below(HOP_CHOICES);
        if (r == 1) hop_play(s, ROM_ANIM_IDLE_A, hop_wait);
        else if (r == 4) hop_play(s, ROM_ANIM_IDLE_B, hop_wait);
        else hop_start(s);
        return;
    }
    s->hop.y += s->hop.vy;
    step = (int32_t)s->hop.dx * (int16_t)rom16(ROM_HOP_SPEEDS + 2u * s->sa.frame_request);
    step = (int32_t)(int16_t)((step * 256) / 0x27) * 64;
    s->hop.x += step;
    s->x = (int16_t)(s->hop.x >> 16);
    s->y = (int16_t)(s->hop.y >> 16);
}

/* ROM 0x5B2C8 */
static void hop_spawn(uint32_t path) {
    SpriteTask *s = sprite_task_spawn(ROM_ANIM_HOP, (int16_t)rom16(path), (int16_t)rom16(path + 2), HOP_ATTR, HOP_LAYER);
    if (!s) return;
    s->update = hop_update;
    s->hop.path = path; s->hop.index = 0; s->hop.dx = 0;
    s->layer = HOP_PATH_LAYER;
    hop_start(s);
}

/* ROM 0x5B23A */
void level1_hopping_animals_start(void) {
    static const uint32_t paths[5] = { 0x5B492, 0x5B4FC, 0x5B56E, 0x5B590, 0x5B5D2 };
    unsigned i;
    for (i = 0; i < 5; i++) hop_spawn(paths[i]);
}
