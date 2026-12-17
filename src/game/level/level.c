#include "level.h"
#include "../game.h"
#include "../collision/surface.h"
#include <stdio.h>

/* ROM 0x770C8: sets the level's two collision trees and empties the surface lists */
void level_data_set(uint32_t a, uint32_t b) {
    gs.level_data_a = a; gs.level_data_b = b;               /* RAM -0x56E0 / -0x56DC */
    surface_lists_reset();
}

/* ROM 0x4267E: restores the camera when the saved checkpoint belongs to this level */
void camera_restore_saved_position(unsigned checkpoint) {
    gs.checkpoint_valid = 0;                                 /* -0x6CAE */
    if ((uint8_t)(checkpoint + 0x55) != gs.checkpoint_level) return;
    gs.checkpoint_valid = 0xFF;
    if (gs.checkpoint_id == 0xFF) return;
    gs.glide_charges = gs.saved.glide_charges;
    gs.player_flags = gs.saved.player_flags;
    gs.camera_x = (int16_t)((gs.saved.x >> 16) - 0xA0);
    gs.camera_y = (int16_t)((gs.saved.y >> 16) - 0xB4);
}

