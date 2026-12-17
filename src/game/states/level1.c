/* Level 1 (ROM 0x7666): setup of the first level. Not finished: see the TODO markers (level content,
 * plane B regions). */
#include "states/states.h"
#include "gfx/fade.h"
#include "gfx/palette.h"
#include "gfx/plane.h"
#include "level/background.h"
#include "level/level.h"
#include "object/world.h"
#include "player/player.h"
#include "object/scripts/scripts.h"
#include "camera/camera_follow.h"
#include "states/level1_content.h"
#include "level/level_anim.h"
#include "level/warp_points.h"
#include "audio_ctl.h"
#include "game.h"
#include <stdio.h>

enum { ROM_LEVEL_OBJECTS = 0xBDCDA, ROM_LEVEL_INDEX = 0xBF0E6, ROM_PALETTE_TABLE = 0x266FDA, ROM_BACKDROP = 0xBDCAE, ROM_BACKGROUND_LIST = 0xC6A6C, ROM_CAMERA_LIST = 0xBF51E,
       ROM_CAMERA_REGIONS = 0x546A6, ROM_PRIORITY_ZONES = 0x5448C, ROM_TILE_ANIMATIONS = 0x10CFE0, ROM_WARP_POINTS = 0xBDCB0, LEVEL1_TRACK = 4, START_CAMERA_X = 8, START_CAMERA_Y = 0x160, VIEW_W = 0x140, VIEW_H = 0xE0 };

/* ROM 0x7666 */
void state_level1(void) {
    gs.level_number = 1;
    if (!gs.demo_mode) audio_stop_all();                    /* ROM 0x766C */
    world_init(0);
    level_data_set(ROM_LEVEL_OBJECTS, ROM_LEVEL_INDEX);
    palette_mgr_init(ROM_PALETTE_TABLE, rom16(ROM_BACKDROP));
    fade_start(FADE_IN_FROM_BLACK, 0, 0, 0x40, 3);
    gs.level_setup_colour = 0xEE;
    gs.player_flags = 0;
    gs.camera_x = START_CAMERA_X; gs.camera_y = START_CAMERA_Y;
    camera_restore_saved_position(0);
    planes_setup_ab(VIEW_W, VIEW_H, gs.camera_x, gs.camera_y, 0, 0, plane_setup_parallax_callback, (void *)(uintptr_t)ROM_BACKGROUND_LIST);
    if (!gs.demo_mode) { gs.music_track = LEVEL1_TRACK; audio_track_play(LEVEL1_TRACK); }   /* ROM 0x76FA */
    level1_palette_cycles_start();
    camera_scroll_init(ROM_CAMERA_LIST);
    warp_points_start(ROM_WARP_POINTS);                     /* unreached: nothing requests a warp */
    tile_animations_start(ROM_TILE_ANIMATIONS);
    level1_spawn_content();
}
