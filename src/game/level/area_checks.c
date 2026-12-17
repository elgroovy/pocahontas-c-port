/* Level 1's area checks. Both tasks stand still while the checks are off (-0x6C79: Pocahontas riding the deer). The other levels' variants
 * (ROM 0x43242..0x43300) are not ported. */
#include "level/area_checks.h"
#include "gfx/leaf_particles.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    ROM_LEAF_PILES = 0x4322A,       /* count - 1, then (x, y) per pile */
    ROM_NO_GUST_AREAS = 0x43238,    /* camera rectangles (x0, y0, x1, y1), ended by a negative word */
    WATER_LINE = 0x404, PRIORITY = 0x8000, FIRST_DELAY = 0x12C, DELAY = 0x258, DELAY_SPREAD = 0x12C,
    PILE_WIDTH = 0x20, PILE_HEIGHT = 0x40, SOUND_PILE = 0x52, PILE_MAX = 8
};

typedef struct GustTask { FrameTask base; int16_t delay; } GustTask;
typedef struct PileTask { FrameTask base; uint8_t burst[PILE_MAX]; } PileTask;

/* ROM 0x43426: a gust now and then, unless the camera shows one of the excluded areas */
static void gust_task(FrameTask *task) {
    GustTask *g = (GustTask *)task; uint32_t a; int16_t x = gs.camera_x, y = gs.camera_y;
    if (gs.engine_paused || !gs.player_area_checks_enabled || --g->delay >= 0) return;
    g->delay = (int16_t)(random_below(DELAY_SPREAD) + DELAY);
    for (a = ROM_NO_GUST_AREAS; !(rom16(a) & 0x8000); a += 8)
        if (!(x > (int16_t)rom16(a + 4) || y > (int16_t)rom16(a + 6) || (int16_t)(x + 0x140) < (int16_t)rom16(a) || (int16_t)(y + 0xE0) < (int16_t)rom16(a + 2))) return;
    leaf_gust_spawn();
}

/* ROM 0x4333A: bursts a leaf pile the first time Pocahontas is in it */
static void pile_task(FrameTask *task) {
    PileTask *t = (PileTask *)task; const OwnerState *p = player.object; unsigned i, last = rom16(ROM_LEAF_PILES);
    if (gs.engine_paused || !gs.player_area_checks_enabled || !p) return;
    for (i = 0; i <= last && i < PILE_MAX; i++) {
        int16_t x = (int16_t)((int16_t)(p->x >> 16) - rom16(ROM_LEAF_PILES + 2 + i * 4)), y = (int16_t)((int16_t)(p->y >> 16) - rom16(ROM_LEAF_PILES + 4 + i * 4));
        if (t->burst[i]) continue;
        x = (int16_t)(x + p->anchor->x);
        if (x < 0) continue;
        y = (int16_t)(y + p->anchor->y);
        if (y < 0 || x >= PILE_WIDTH || y >= PILE_HEIGHT) continue;
        t->burst[i] = 1;
        if (gs.sfx_enabled) audio_effect_play(SOUND_PILE);
        leaf_burst_spawn();
    }
}

/* ROM 0x4320C, 0x43306, 0x43400 */
void level1_area_checks_start(void) {
    GustTask *g;
    leaf_particles_reset();
    g = (GustTask *)frame_task_register(sizeof *g, PRIORITY, gust_task);
    if (g) g->delay = FIRST_DELAY;
    gs.water_line = WATER_LINE;
    gs.player_area_checks_enabled = 1;
    frame_task_register(sizeof(PileTask), PRIORITY, pile_task);
}
