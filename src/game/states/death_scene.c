/* The death of Pocahontas: the watch task of a level (ROM 0x42710..0x427E6) notices a death zone or a lost last life, fades to white and
 * switches to the death scene (state 0x427F0, group 0x42870), a full screen animation that leads to the game over screen (0x3069E). */
#include "states/death_scene.h"
#include "states/states.h"
#include "core/frame_task.h"
#include "object/world.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "assets/bhc3_blocks.h"
#include "level/death_zones.h"
#include "gfx/palette.h"
#include "gfx/fade.h"
#include "player/player.h"
#include "input/pad.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    WATCH_PRIORITY = 0x1000, SILENCE_PRIORITY = 0x4000, WAIT_PRIORITY = 0x8000,
    ROM_PALETTE_TABLE = 0x267166, TPL_SCENE = 0x42870, TPL_SPRITE_FALL = 0x42910, TPL_SECOND_PART = 0x42924, TPL_SPRITE_STREAMED = 0x429DA,
    ROM_STREAMED_BLOCK = 0x29E11C, ROM_ANIM_SECOND_PART = 0x2714AA, SCRIPT_GROUP_END = 0x77524,
    SOUND_DEATH = 0x3F, EXTRA_FRAMES = 0x1E, FADE_ALL = 0x40
};

/* ROM 0x4285E: after the game over screen */
static void after_game_over(void) {
    if (gs.continue_chosen) state_request(gs.restart_state_fn);
    else state_request(state_startup);
}

typedef struct WaitTask { FrameTask base; uint16_t frames; uint8_t fading; } WaitTask;

/* ROM 0x429EE, 0x42A1A: waits out the animation (Start skips it), fades to black and leaves for the game over screen */
static void wait_task(FrameTask *task) {
    WaitTask *w = (WaitTask *)task;
    if (w->fading) {
        if (!fade_finished(FADE_TO_BLACK)) return;
        gs.continuation_fn = after_game_over;
        state_request(state_game_over);
        return;
    }
    if (!(fade_finished(FADE_IN_FROM_BLACK) && (pad[0].pressed & PAD_START)) && w->base.timer) return;
    w->fading = 1;
    fade_start(FADE_TO_BLACK, 0, 0, FADE_ALL, 3);
}

static void scene_idle(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }    /* ROM 0x4290E, 0x429BC */

static void first_part_ctrl(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x428B0 */
    (void)link;
    if ((o->events & (EV(0, 0) | EV(1, 2))) != (EV(0, 0) | EV(1, 2))) return;
    o->initial_frame = 0;
    container_enter_template(self, TPL_SECOND_PART, o);
}
static void first_part_init(Object *self, Object **link, OwnerState *o) {                                /* ROM 0x428D0 */
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_FALL, o);
    o->base_attr ^= 0x800;
    o->events &= ~(uint32_t)EV(1, 2);
    bhc3_block_load(ROM_STREAMED_BLOCK);
}

static void second_part_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x4293C, 0x429BE */
    if (!(o->events & EV(1, 2))) return;
    bhc3_block_free(ROM_STREAMED_BLOCK);
    script_run(SCRIPT_GROUP_END, self, link, o);
}
/* ROM 0x4294A: the wait is as long as the animation (frame count times the first frame's duration) plus half a second */
static void second_part_init(Object *self, Object **link, OwnerState *o) {
    WaitTask *w;
    (void)link;
    container_spawn_in_list_a(self, TPL_SPRITE_STREAMED, o);
    o->events &= ~(uint32_t)EV(1, 2);
    w = (WaitTask *)frame_task_register(sizeof *w, WAIT_PRIORITY, wait_task);
    if (w) w->base.timer = (uint16_t)(rom16(ROM_ANIM_SECOND_PART) * (rom8(ROM_ANIM_SECOND_PART + 0xC) & 0x7F) + EXTRA_FRAMES);
    if (gs.sfx_enabled) audio_effect_play(SOUND_DEATH);
}

/* ROM 0x427F0 */
void state_death_scene(void) {
    Object *group;
    audio_stop_all();
    world_init(0);
    palette_mgr_init(ROM_PALETTE_TABLE, 0);
    group = world_spawn(TPL_SCENE);
    if (group) player.object = group->data.container.actor;
    fade_start(FADE_IN_FROM_WHITE, 0, 0, FADE_ALL, 7);
}

/* ROM 0x427CC: once the white fade is done, silence and leave */
static void silence_task(FrameTask *task) {
    (void)task;
    if (!fade_finished(FADE_TO_WHITE)) return;
    audio_stop_all();
    state_request(state_death_scene);
}

/* ROM 0x42732, 0x42748 */
static void watch_task(FrameTask *task) {
    if (!gs.death_pending) {
        if (player.object && death_zone_contains((int16_t)(player.object->x >> 16), (int16_t)(player.object->y >> 16))) gs.death_pending = 0xFF;
        return;
    }
    frame_task_unregister(task);
    if (player.object) { player.object->input_locked = 0xFF; player.object->events &= 0xFFFFF000u; }
    frame_task_register(sizeof(FrameTask), SILENCE_PRIORITY, silence_task);
    fade_start(FADE_TO_WHITE, 0, 0, FADE_ALL, 5);
    audio_stop_all();
}

/* ROM 0x42710 */
void death_watch_start(void) {
    gs.death_pending = 0;
    frame_task_register(sizeof(FrameTask), WATCH_PRIORITY, watch_task);
}

void objscripts_register_death_scene(void) {
    script_register(0x428B0, first_part_ctrl); script_register(0x428D0, first_part_init); script_register(0x4290E, scene_idle);
    script_register(0x4293C, second_part_ctrl); script_register(0x4294A, second_part_init); script_register(0x429BC, scene_idle);
}
