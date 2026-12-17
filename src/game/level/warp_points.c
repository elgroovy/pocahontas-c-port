/* Warp points: when the request byte (-0x6E50) changes, Pocahontas is moved to that entry of the level's table {count, -, (x, y) pairs}.
 * Unreached: nothing in the ROM writes a request other than clearing it, so it presumably was driven by hand while the game was developed. */
#include "level/warp_points.h"
#include "core/frame_task.h"
#include "collision/ground.h"
#include "player/player.h"
#include "game.h"

enum { PRIORITY = 0x8000 };

typedef struct WarpTask { FrameTask base; uint32_t table; } WarpTask;

/* ROM 0x49B8 */
static void warp_task(FrameTask *task) {
    const WarpTask *w = (const WarpTask *)task; OwnerState *p = player.object; uint8_t want = gs.warp_request; uint32_t entry;
    if (want == gs.warp_done) return;
    if (want > rom8(w->table)) { gs.warp_request = 0; gs.warp_done = 0; return; }
    gs.warp_done = want;
    entry = w->table + 2 + 4u * want;
    if (!p) return;
    if (p->ground_ref) collision_actor_detach(p);
    p->x = (int32_t)(((uint32_t)p->x & 0xFFFF) | ((uint32_t)rom16(entry) << 16));
    p->y = (int32_t)(((uint32_t)p->y & 0xFFFF) | ((uint32_t)rom16(entry + 2) << 16));
}

/* ROM 0x4A0A */
void warp_points_start(uint32_t table) {
    WarpTask *w;
    gs.warp_request = 0; gs.warp_done = 0;
    w = (WarpTask *)frame_task_register(sizeof *w, PRIORITY, warp_task);
    if (w) w->table = table;
}
