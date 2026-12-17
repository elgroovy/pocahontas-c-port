/* Level 1 content spawn (ROM 0x5419C level1_spawn_content): creates every actor of the level in the original order. Spawn routines of the
 * original are named by the template they create (address based placeholders until the behaviour of the actor is known). */
#include "audio_ctl.h"
#include "states/level1_content.h"
#include "object/world.h"
#include "object/scripts/scripts.h"
#include "meeko/meeko.h"
#include "player/player.h"
#include "camera/camera_follow.h"
#include "level/trigger_lines.h"
#include "level/level_hints.h"
#include "level/death_zones.h"
#include "level/area_checks.h"
#include "gfx/flowers.h"
#include "gfx/flocks.h"
#include "gfx/critters.h"
#include "gfx/scenery_anim.h"
#include "gfx/bubbles.h"
#include "level/checkpoint.h"
#include "states/pause_screen.h"
#include "level/pickups.h"
#include "states/death_scene.h"
#include "gfx/sprite_task.h"
#include "states/states.h"
#include "game.h"
#include <stdio.h>

enum {
    ROM_CAMERA_REGIONS = 0x546A6, ROM_PRIORITY_ZONES = 0x5448C, ROM_WIND_WAYPOINTS = 0x54972, ROM_BUBBLE_POINTS = 0x54518, ROM_WATER_AREAS = 0x54614, ROM_MEEKO_ITEMS = 0x544B6, ROM_DEATH_ZONES = 0x54A62, ROM_TRIGGER_LINES = 0x548C6, ROM_PLAYER_LEDGES = 0x54802, ROM_PLAYER_LEDGES_B = 0x548C4,
    ROM_MEEKO_CLIMB_LIST = 0x54710, ROM_MEEKO_WALL_LIST = 0x54758,
    TPL_TWIG_DEBRIS = 0x478B2, TPL_GROUP_61EEC = 0x61EEC, TPL_GROUP_48C2E = 0x48C2E, TPL_GROUP_493A2 = 0x493A2, TPL_BOULDER_GROUP = 0x49D86,
    TPL_GATE_4FFEA = 0x4FFEA, TPL_GROUP_50316 = 0x50316, ROM_LIST_50018 = 0x50018, ROM_LIST_50194 = 0x50194,
    TPL_GATE_4558C = 0x4558C, TPL_GROUP_455C4 = 0x455C4, TPL_GROUP_467D2 = 0x467D2,
    TPL_GROUP_47176 = 0x47176, TPL_GATE_4AE62 = 0x4AE62, TPL_GROUP_4AE82 = 0x4AE82, ROM_LIST_4AE76 = 0x4AE76,
    TPL_GROUP_4DAD4 = 0x4DAD4, TPL_GROUP_4DB54 = 0x4DB54, TPL_GROUP_4DB20 = 0x4DB20, TPL_GROUP_4486A = 0x4486A, TPL_GROUP_564D2 = 0x564D2,
    TPL_GROUP_445EC = 0x445EC, ROM_LIST_5447C = 0x5447C, ROM_LIST_54484 = 0x54484, TPL_GROUP_568EA = 0x568EA, TPL_GROUP_617B6 = 0x617B6,
    ROM_ANIM_SPRITE_11F0 = 0x288DD6, ROM_ANIM_TAKEOFF_WAIT = 0x288968, ROM_ANIM_TAKEOFF_FLY = 0x288C4E, TAKEOFF_ATTR = 0x8860, SOUND_TAKE_OFF = 0x15, SPRITE_ATTR_BEHIND = 0x80E0, SPRITE_LAYER = 0x40
};

/* Spawns a spawn_group template onto the world list and places its actor (the pattern shared by most spawn routines) */
/* what the level spawn routines do: a group onto the world list at (x, y) */
static Object *spawn_group_at(uint32_t tpl, int16_t x, int16_t y) {
    Object *g = world_spawn(tpl); OwnerState *o;
    if (!g) return 0;
    o = g->data.container.actor;
    o->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)o->y & 0xFFFF));
    return g;
}
/* same onto a sub-list (the children of a view region gate) */
/* the same into a given list */
static Object *spawn_group_in(uint32_t tpl, Object **list, int16_t x, int16_t y) {
    Object *g = object_spawn_to_list(tpl, list, world_owner()); OwnerState *o;
    if (!g) return 0;
    o = g->data.container.actor;
    o->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)o->x & 0xFFFF));
    o->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)o->y & 0xFFFF));
    return g;
}

static void spawn_twig_debris(int16_t x, int16_t y) { spawn_group_at(TPL_TWIG_DEBRIS, x, y); }                    /* ROM 0x4788C */
static void spawn_twig_debris_variant(int16_t x, int16_t y) { spawn_group_at(TPL_GROUP_61EEC, x, y); }                    /* ROM 0x61EC6 */
static void spawn_push_block(int16_t x, int16_t y) { spawn_group_at(TPL_GROUP_4486A, x, y); }                    /* ROM 0x44846 */
static void spawn_glide_spot(int16_t x, int16_t y) { spawn_group_at(TPL_GROUP_564D2, x, y); }                   /* ROM 0x564AC */
static void spawn_gap_spot(int16_t x, int16_t y) { spawn_group_at(TPL_GROUP_568EA, x, y); }                   /* ROM 0x568C4 */
static void spawn_zone_watch(int16_t x, int16_t y, uint32_t rom_list) {                                          /* ROM 0x445BC */
    Object *g = spawn_group_at(TPL_GROUP_445EC, x, y);
    if (g) g->data.container.actor->spawn_list_a = rom_list;
}
static void spawn_deer_and_bushes(void) {                                                                              /* ROM 0x48C0E */
    gs.level_event_flags &= ~3u;
    world_spawn(TPL_GROUP_48C2E);
    world_spawn(TPL_GROUP_493A2);                                                                                   /* ROM 0x49396 */
}
static void spawn_boulder(void) { gs.boulder_group = spawn_group_at(TPL_BOULDER_GROUP, 0x585, 0x3C0); }              /* ROM 0x49D44 */

static void spawn_otters(void) {                                                                                /* ROM 0x4FFB0 */
    Object *gate = world_spawn(TPL_GATE_4FFEA); Object *c; static const struct { int16_t x, y; uint32_t list; } e[2] = { { 0x636, 0x460, ROM_LIST_50018 }, { 0x472, 0x3A0, ROM_LIST_50194 } };
    unsigned i;
    if (!gate) return;
    for (i = 0; i < 2; i++) {                                                                                       /* ROM 0x502E4 */
        c = spawn_group_in(TPL_GROUP_50316, &gate->data.view_gate.children, e[i].x, e[i].y);
        if (c) { c->data.container.actor->spawn_list_b = e[i].list; c->data.container.actor->spawn_param = 0; }
    }
}
static void spawn_leaf_platforms(void) {                                                                                /* ROM 0x45536 */
    static const Point16 p[4] = { { 0xB52, 0x3FF }, { 0xBA2, 0x407 }, { 0xBF2, 0x400 }, { 0xC42, 0x404 } };
    Object *gate = world_spawn(TPL_GATE_4558C); unsigned i;
    if (!gate) return;
    for (i = 0; i < 4; i++) spawn_group_in(TPL_GROUP_455C4, &gate->data.view_gate.children, p[i].x, p[i].y);        /* ROM 0x455A0 */
    spawn_group_in(TPL_GROUP_467D2, &gate->data.view_gate.children, 0xB52, 0x3F9);                                  /* ROM 0x467AE */
}
static void spawn_swarm_group(void) {                                                                              /* ROM 0x47148 */
    swarm_spawn();
}
static void spawn_second_log(void) {                                                                               /* ROM 0x4ADFE */
    Object *gate = world_spawn(TPL_GATE_4AE62), *first, *g;
    if (!gate) return;
    first = floating_log_spawn_in(&gate->data.view_gate.children, 0x119D, 0x4E0, 0, 0x10, 0x7FEF, 0x10, 0x7FEF);           /* ROM 0x44DC6 */
    g = object_spawn_to_list(TPL_GROUP_4AE82, &gate->data.view_gate.children, world_owner());
    if (!g || !first) return;
    g->data.container.actor->parent_actor = first->data.container.actor;
    g->data.container.actor->block_line = trigger_lines_append(ROM_LIST_4AE76);
    g->data.container.actor->spawn_param = 0;
}
static void spawn_flying_helper(void) {                                                                                /* ROM 0x4DA7C */
    world_spawn(TPL_GROUP_4DAD4);                                                                                   /* ROM 0x4DAC8 */
    world_spawn(TPL_GROUP_4DB54);                                                                                   /* ROM 0x4DB48 */
    spawn_group_at(TPL_GROUP_4DB20, 0x1342, 0x1D9);                                                                 /* ROM 0x4DAFC */
    spawn_group_at(TPL_GROUP_4DB20, 0x1352, 0x1DC);
}

/* ROM 0x552E2: the sprite leaves, up and to the right */
static void takeoff_leaving(SpriteTask *s) { s->y--; s->x += 2; }

/* ROM 0x5529E: when the waiting animation has finished once, it takes off with a sound */
static void takeoff_waiting(SpriteTask *s) {
    if (!(s->sa.event_bit & SPRITE_TASK_FINISHED)) return;
    if (gs.sfx_enabled) audio_effect_play(SOUND_TAKE_OFF);
    s->update = takeoff_leaving;
    s->sa.event_bit |= SPRITE_TASK_WRAP | 0x08;
    sprite_task_set_animation(s, ROM_ANIM_TAKEOFF_FLY);
}

static void spawn_takeoff_sprite(int16_t x, int16_t y, uint16_t attr) {                                          /* ROM 0x55274 */
    SpriteTask *s = sprite_task_spawn(ROM_ANIM_TAKEOFF_WAIT, x, y, (uint16_t)(attr | TAKEOFF_ATTR), SPRITE_LAYER);
    if (s) s->update = takeoff_waiting;
}

void level1_spawn_content(void) {                                                                                   /* ROM 0x5419C */
    if (!gs.checkpoint_valid) { gs.checkpoint_id = 0xFF; gs.player_flags = 0; }
    gs.restart_state_fn = state_level1;                                                                             /* -0x6CAC = 0x7666 */
    meeko.first_climb_passed = 0; meeko.first_hint_armed = 0;
    level_hints_init();
    gs.death_zones_off = 0;
    camera_follow_init(ROM_CAMERA_REGIONS);
    floating_log_reset();
    /* ROM 0x55348 clears two bits of -0x6B54 before the whole word is cleared */
    gs.level_event_flags = 0; gs.dac_stream = 0;
    trigger_lines_reset();
    player.trigger_lines = ROM_TRIGGER_LINES;                                                                       /* ROM 0x430DE */
    death_zones_set(ROM_DEATH_ZONES);
    if (!gs.demo_mode) wind_guide_waypoints_start(ROM_WIND_WAYPOINTS);
    meeko_spawn(ROM_MEEKO_CLIMB_LIST, ROM_MEEKO_WALL_LIST, 0x60, 0x228, 0);
    meeko_items_start(ROM_MEEKO_ITEMS);
    player_create(ROM_PLAYER_LEDGES, ROM_PLAYER_LEDGES_B, 0x30, 0x238, 0);
    meeko.appear_pending = 0; meeko.not_in_level = 0;
    death_watch_start();
    player.priority_zone_list = ROM_PRIORITY_ZONES;                                                                          /* level1_fn_061544 */
    floating_log_spawn(0x22C, 0x1A8, 0, 0x10, 0x24C, 0x123, 0x7FEF);
    spawn_twig_debris(0x25C, 0x1AC); spawn_twig_debris(0x113, 0x236);
    spawn_twig_debris_variant(0xA80, 0x3B0);
    spawn_deer_and_bushes();
    spawn_boulder();
    spawn_otters();
    spawn_leaf_platforms();
    floating_log_spawn(0xA42, 0x3BC, 0x8001, 0x10, 0x7FEF, 0x10, 0x7FEF);
    floating_log_spawn(0x1696, 0x398, 0, 0x10, 0x16A7, 0x1510, 0x7FEF);
    spawn_twig_debris(0x16B7, 0x39D); spawn_twig_debris(0x1500, 0x43A);
    spawn_swarm_group();
    spawn_flying_helper();
    spawn_second_log();
    spawn_push_block(0x8C0, 0x407);
    level1_area_checks_start();
    spawn_glide_spot(0x1420, 0x1D5);
    spawn_zone_watch(0x370, 0x140, ROM_LIST_5447C);
    spawn_zone_watch(0x494, 0x286, ROM_LIST_54484);
    level1_flowers_start();
    level1_butterflies_start();
    spawn_gap_spot(0x7B8, 0x178); spawn_gap_spot(0x5E0, 0x344);
    world_spawn(TPL_GROUP_617B6);                                                                                   /* ROM 0x617AA */
    pause_screen_start();
    bubbles_start(ROM_BUBBLE_POINTS, ROM_WATER_AREAS, 0x10);
    level1_hopping_animals_start();
    level_flocks_start();
    level_random_effects_start();
    level_insects_start();
    level_glide_pickups_start();
    spawn_takeoff_sprite(0x782, 0x3E3, 0); spawn_takeoff_sprite(0x8EF, 0x3D1, 0x8000); spawn_takeoff_sprite(0xB3F, 0x3C9, 0x8000);
    level_scenery_anim_start();
    level_collection_piece_start();
    sprite_task_spawn(ROM_ANIM_SPRITE_11F0, 0x11F0, 0x445, SPRITE_ATTR_BEHIND, SPRITE_LAYER);
    {   /* ROM 0x5443A..0x5447A: signs, restore, and how she enters */
        int32_t start_x = player.object ? player.object->x : 0;
        checkpoint_setup(0);
        checkpoint_restore();
        if (!gs.demo_mode) {
            if (gs.saved.x == start_x) {
                level_entrance_walk_in();
                world_spawn(0x5A6D6);                                                                               /* ROM 0x5A6C8: Meeko's intro */
            } else level_entrance_leaves();
        }
    }
}
