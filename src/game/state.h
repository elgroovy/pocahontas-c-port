/* All mutable game state (the original's work-RAM variables as fields; the comment gives the a5-relative RAM offset). */
#ifndef STATE_H
#define STATE_H
#include <stdint.h>

typedef struct Point16 { int16_t x, y; } Point16;      /* an x/y pair of words, as the original keeps positions side by side */

enum { HINT_COUNT = 20 };
/* one timed hint (6 bytes in RAM): countdown, offset of its message from ROM 0x117F8, finished flag */
typedef struct HintTimer { uint16_t frames, message; uint8_t done; } HintTimer;

/* the checkpoint save block (RAM -0x6CE0) */
typedef struct SaveBlock {
    uint8_t  glide_charges;
    int32_t  x, y, meeko_x, meeko_y;
    uint16_t meeko_items_count;
    uint32_t player_flags, meeko_items_taken, hints_done, wind_waypoint_cursor, wind_waypoint;
    uint16_t collected_pieces, lives;
} SaveBlock;

typedef struct GameState {
    uint16_t frame_counter;
    uint8_t  level3_far_area;       /* -0x6878: level 3, camera right of x 0xA00 (read by level 3 code) */
    uint16_t level_number;          /* -0x6E52: 1..6 while a level runs */
    uint8_t     meeko_was_stung;  /* -0x6D90: the swarm caught Meeko */
    uint8_t     sting_hint_shown;  /* -0x6D91: the message after the sting was requested */
    uint8_t     puzzle_message_shown;  /* -0x6D8D: level 1's message after Pocahontas gets ahead of Meeko */
    HintTimer   hints[HINT_COUNT];  /* -0x6E0C: the timed hints (level/level_hints.h) */
    uint8_t     death_pending;  /* -0x6B02: the player died, the watch task starts the death sequence */
    uint32_t    death_zone_list;  /* -0x6C76: the level's death rectangles; also where Meeko is rescued from */
    uint8_t     continue_chosen;  /* -0x6D42: the game over screen chose to restart the level */
    void      (*continuation_fn)(void);  /* -0x6D8A: the state that follows an in-between screen (game over, Meeko bonus) */
    uint8_t     player_area_checks_enabled;  /* -0x6C79: the camera/area watch tasks look at the player (0 while she rides the deer) */
    uint16_t    water_line;       /* -0x6C8A: world y below which falling debris and leaves are gone */
    uint8_t     leaf_groups;      /* -0x6C7A: leaf particle groups alive (they share the tiles) */
    uint16_t    flock_users;      /* -0x6BB6: flying groups on screen */
    uint16_t    flock_tiles;      /* -0x6BB8: VRAM address of their tiles */
    uint16_t    leaf_tiles[3];    /* -0x6C88: VRAM address of each leaf colour's tiles */
    uint16_t    leaf_last_line;   /* -0x6C7C: last palette line the leftward leaves used */
    uint8_t     boulder_splashed;  /* -0x6AB2: the level 1 boulder has fallen into the water (the otters react) */
    uint16_t    powhatan_gesture;  /* -0x6C6E: talking pose Powhatan is asked for in the end scene (0 or less = stop) */
    int16_t  camera_x;              /* -0x6814: plane A scroll x in pixels */
    int16_t  camera_y;              /* -0x6810: plane A scroll y */
    uint32_t player_flags;          /* -0x6D28: bit 6 (0x40) = special palette handling disabled */
    uint16_t palette_fade_level;    /* -0x380A: darkening applied by palette_set_write_line (0 = none) */
    uint8_t  timer_frame_in_second; /* -0x7DD9: counts 60..0 frames */
    uint8_t  timer_second_in_minute;/* -0x7DD8: counts 60..0 seconds */
    uint16_t timer_minutes_elapsed; /* -0x6D52 */
    uint8_t  frame_loop_done;       /* -0x7DE2: set by state code to leave frame_update_loop */
    int16_t  actor_origin_x;        /* -0x6860: world position sprite actors are placed relative to (set by the player/camera code) */
    int16_t  actor_origin_y;        /* -0x685E */
    uint8_t  actor_palette_refresh; /* -0x6850: when set, visible sprite actors re-acquire their palette every frame */
    uint16_t actors_drawn;          /* -0x6862: sprite actors drawn this frame */
    Point16  camera_anchor;         /* -0x685A/-0x6858: position the actors are placed against; copied to actor_origin by world_tick */
    uint8_t  group_kill_request;    /* -0x56CC: set by scripts to make the running spawn_group destroy itself after its pass */
    uint16_t group_count;           /* -0x56CE: spawn_group objects alive */
    uint8_t  engine_paused;         /* -0x6E4A: world_tick does nothing while set */
    uint8_t  engine_ticks;          /* -0x6854: counts engine ticks (wraps), also stamps terrain segments */
    uint8_t  engine_divider;        /* -0x6724: the world list runs when this counts down to 0 ... */
    uint8_t  engine_divider_reload; /* -0x6723: ... and is reloaded from here (1 = every frame) */
    uint8_t  log_counter;           /* -0x6B4F: character ids handed to the floating logs, counting down from 0xFF */
    uint8_t  log_rolling;           /* -0x6B50: the rolling sound of a floating log is running */
    uint8_t     log_fell_off;  /* -0x6B4E: the log fell past the end of its run */
    struct OwnerState *leaf_platform;  /* -0x6B4C: actor of the falling leaf platform */
    uint32_t    leaf_water_line;  /* -0x6B48: water line the leaf platform splashes on */
    struct OwnerState *wind_guide_actor;    /* -0x6BB2: actor block of the wind guide group (written at ROM 0x5537A, 0x553AE; no reader found) */
    struct OwnerState *wind_target;         /* -0x6BAA: actor the wind flies to (picked when it starts) */
    int32_t     wind_offset_x, wind_offset_y;  /* -0x6BA2 / -0x6B9E: 16.16 offset the leaves keep from what they follow */
    int32_t     wind_counter;               /* -0x6BA6: loops made by the current figure */
    uint16_t    wind_turned;                /* -0x6B9A: the wind was flipped to face its target */
    uint8_t     wind_kind;                  /* -0x6B88: what the wind reached (1 = Pocahontas, 6 / 0xF = a character it blows on) */
    uint16_t    wind_attr;                  /* -0x6B8A: flip bits of the direction towards the waypoint */
    uint8_t     wind_direction;             /* -0x6B8C: that direction, 0..11 (the original stores it times 4) */
    uint32_t    wind_waypoint_cursor;       /* -0x6B96: ROM address in the waypoint list */
    uint32_t    wind_waypoint;              /* -0x6B92: ROM address of the waypoint the wind points to */
    uint16_t    wind_waypoint_timer;        /* -0x6B8E */
    struct OwnerState *meeko_actor;  /* -0x6B78: Meeko's actor block */
    struct OwnerState *hive_disturber; /* -0x6AD6: a second actor that knocks beehives down (written by a later level, ROM 0x6289C) */
    uint8_t  player_character_id;   /* -0x56E4: which character the player controls (1 = default) */
    uint8_t  pad_source_flag;       /* -0x56C6: cleared by pad_input_source init */
    uint8_t  scroll_override;       /* -0x7DDD: scroll_registers_update writes the block below to VSRAM instead of the plane scrolls */
    const uint8_t *scroll_override_data; /* -0x6E3C: 40 big-endian words */
    uint8_t  plane_scroll_frozen;   /* -0x571E: planes_scroll_update does nothing (cleared by plane_view_init) */
    uint8_t  plane_swap;            /* -0x7DE4: planes A and B have exchanged their nametables */
    uint8_t  plane_swap_shown;      /* -0x7DE3: swap state last written to the VDP registers */
    uint8_t  sprite_limit;          /* -0x524A: sprites a frame may hold */
    uint8_t  snapshot_freeze;       /* -0x3E42 */
    uint8_t  snapshot_pending;      /* -0x3E41 */
    /* boot flags (-0x7DE1.. / -0x6E2B..): set by game_init, meaning not yet determined (named by address until their users are ported) */
    uint8_t     boot_unused_flag_5;  /* -0x7DE1: set at boot; no reader found */
    uint8_t     boot_unused_flag_4;  /* -0x7DE0: set at boot; no reader found */
    uint8_t     boot_unused_flag_3;  /* -0x7DDF: cleared at boot; no reader found */
    uint8_t     boot_unused_flag_2;  /* -0x7DDE: cleared at boot; no reader found */
    uint8_t     demo_mode;  /* -0x7DD7: an attract mode demo is running */
    uint8_t     music_track;  /* -0x7DDA: music track of the current screen or level */
    uint8_t     sound_paused;    /* -0x3E2D: set between audio_pause and audio_resume */
    uint8_t     sound_disabled;  /* -0x3E2E: effects are ignored until the sound driver is up */
    uint16_t    lives;  /* -0x6D22: lives left */
    uint8_t  last_track;            /* -0x3E2C: last track started by audio_track_play */
    uint8_t     menu_cursor_ready;  /* -0x6E20: the menu cursor object is ready */
    uint8_t     options_page_shown;  /* -0x6E23 */
    uint8_t     story_unused_flag;  /* -0x6E28: cleared by the story screen; no reader found */
    uint8_t     start_game_buttons;  /* -0x6E2C: buttons pressed when START GAME was chosen */
    /* -0x6E2E: VRAM address of the 8x16 font tiles */
    uint16_t    font_vram;
    uint8_t     checkpoint_id;  /* -0x6CB0: saved checkpoint (0xFF = none) */
    uint8_t     checkpoint_level;  /* -0x6CAF: level the saved checkpoint belongs to (+0x55) */
    SaveBlock   saved;            /* -0x6CE0 */
    uint8_t     hints_enabled;  /* -0x6E25: hints option */
    uint8_t     sfx_enabled;  /* -0x6E24: sound effects option */
    uint8_t     music_enabled;  /* -0x6E26: music option */
    uint8_t     boot_unused_flag_1;  /* -0x6E2B: cleared at boot; no reader found */
    uint8_t     menu_option;  /* -0x6E22: selected line of the options page */
    uint8_t     sound_test_index;  /* -0x6E21: selected sound test entry */
    uint8_t     menu_on_options;  /* -0x6E27: main menu cursor on OPTIONS (else START GAME) */
    uint8_t     death_zones_off;  /* -0x6E2A: skips the death zone checks */
    uint8_t     glide_charges;  /* -0x6CF1: glides the player may still use */
    uint32_t    glide_pickups_taken;  /* -0x6D36: one bit per glide charge pickup of the level */
    uint16_t    collected_pieces;     /* -0x6D32: collection pieces found (part of the password) */
    uint16_t    meeko_items_count;    /* -0x6B0E: items Meeko has collected in the level */
    uint8_t     password_level;  /* -0x6D54: the level (1..3) the password stands for; set when a level ends with 12 or more collectibles */
    uint8_t     password_code[16];  /* -0x6D74: picture number and characters of the password shown or typed */
    uint8_t     warp_request, warp_done;  /* -0x6E50 / -0x6E4F: warp point asked for and last one used */
    uint8_t     stone_slab_moving;  /* -0x6B7E */
    uint32_t    meeko_items_taken;    /* -0x6B0C: one bit per item */
    uint8_t     demo_index;  /* -0x7DD6: which attract mode demo comes next */
    uint8_t  vblank_divider, vblank_divider_shown; /* -0x7DDC / -0x7DDB */
    uint8_t  fade_done[9];          /* -0x3808..: non-zero once the fade of that mode has finished (cleared when one starts) */
    uint8_t  view_gate_outside;     /* -0x6851: set while a view_region_gate runs its children although the camera is outside the region */
    uint8_t  debug_flash_enable;    /* -0x6853: draws raster timing colours into CRAM when set */
    uint32_t level_data_a, level_data_b; /* -0x56E0 / -0x56DC: ROM pointers set by level_data_set */
    uint32_t camera_list;           /* -0x6E72: camera region list of the level (plane B backgrounds) */
    uint8_t  checkpoint_valid;      /* -0x6CAE */
    uint16_t hud_palette;           /* -0x68F4: palette line code of the HUD sprites (set by the level palette code, not ported yet) */
    /* -0x6E49 / -0x6E48 / -0x56E3 */
    uint8_t     pause_requested;  /* -0x6E49: Start was pressed during play */
    uint8_t     player_created;  /* -0x6E48: set when the player is created */
    uint8_t     player_character_shown;
    int16_t  camera_target_x, camera_target_y; /* -0x56EC / -0x56EA: offset the camera follows the player at (set by the player states) */
    uint8_t     camera_jump_pending;  /* -0x6E74: a camera jump is fading out (level/camera_jump.c) */
    uint32_t    health_refill_cheat;  /* -0x673C: enables the health refill (never written by the game code found) */
    uint16_t    level_setup_colour;  /* -0x3888: set to 0xEE by the level 1 setup; no reader found */
    void   (*restart_state_fn)(void);  /* -0x6CAC: state restarted after a death (level 1 stores 0x7666) */
        uint32_t    dac_stream;  /* -0x6E10: handle of the streamed sample being played */
    uint32_t    level_event_flags;  /* -0x6B54: one bit per one-shot event of the level */
    struct Object *boulder_group;  /* -0x6AB0: the level 1 boulder group (the otters look where it is) */
    void   (*game_state_fn)(void);  /* -0x7DE8: current game state, run by the main loop */
} GameState;

extern GameState gs;

/* Read a 16 bit word at a 68000 bus address of a buffer the VDP DMA reads from (work RAM mirror). */
uint16_t state_bus_read16(uint32_t addr);
#endif
