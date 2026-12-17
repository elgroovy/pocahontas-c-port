/* Tests of the sprite pipeline (gfx/sprite, object/anim, objtype_sprite_actor) against a real ROM template. Needs gen/rom.bin. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "gfx/palette.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/sprite.h"
#include "object/object.h"
#include "object/anim.h"
#include "object/types/sprite_actor.h"
#include "object/world.h"
#include "core/frame_task.h"
#include "collision/terrain_segment.h"

const uint8_t *g_rom; size_t g_rom_len;
static unsigned n_data;
void hw_vdp_ctrl(uint16_t w) { (void)w; } void hw_vdp_data(uint16_t w) { (void)w; n_data++; }
uint8_t hw_read_pad(int p) { (void)p; return 0xFF; } void hw_audio_start(void) {} void hw_audio_send(const uint8_t *b, int n) { (void)b; (void)n; } uint8_t hw_audio_var(uint8_t i) { (void)i; return 0; }
void hw_fatal(const char *m) { puts(m); exit(2); } void hw_frame_done(void) {}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void setup(void) {
    palette_mgr_init(ROM_PALETTE_TABLE_0, 0); vram_blocks_init(0x1E6C); dma_queue_reset(); sprite_buffer_reset();
    object_system_init(); object_type_register(7, &objtype_sprite_actor); object_type_register(8, &objtype_streamed_sprite_actor);
    memset(&gs, 0, sizeof gs);
}

/* follows the VDP link chain from sprite 0; returns the number of sprites reached (stops at link 0) */
static unsigned chain_length(void) {
    const SpriteEntry *t = sprite_table(); unsigned n = 1, i = 0;
    while ((t[i].size_link & 0xFF) != 0 && n < SPRITE_MAX + 1) { i = t[i].size_link & 0xFF; n++; }
    return n;
}

static void test_actor(void) {
    const uint32_t tpl = 0x013B42; uint32_t anim = rom32(tpl + 0xC) & 0xFFFFFF, entry, rec;
    OwnerState owner; Object *list = 0; Object *o; uint16_t free_before; unsigned parts; const SpriteEntry *t;
    int16_t cx, cy;
    setup(); memset(&owner, 0, sizeof owner); owner.layer = SPRITE_LAYER_DEFAULT;
    cx = (int16_t)((int16_t)rom16(anim + ANIM_BOX_X0) / 2 + (int16_t)rom16(anim + ANIM_BOX_X1) / 2);
    cy = (int16_t)((int16_t)rom16(anim + ANIM_BOX_Y0) / 2 + (int16_t)rom16(anim + ANIM_BOX_Y1) / 2);
    gs.actor_origin_x = cx; gs.actor_origin_y = cy; gs.camera_x = 0; gs.camera_y = 0;
    free_before = vram_free_bytes();
    o = object_spawn_to_list(tpl, &list, &owner); CHECK(o && list == o);
    CHECK(o->data.sprite_actor.tile_attr != ANIM_TILE_ATTR_NONE);                    /* inside the visibility box: resources reserved */
    CHECK(vram_free_bytes() < free_before);
    object_run_list(&list, &owner);
    entry = o->data.sprite_actor.frame_entry; CHECK(entry == anim + ANIM_ENTRIES);   /* requested frame 0 */
    rec = rom32(entry) & 0xFFFFFF; parts = rom16(rec);
    CHECK(sprite_count() == parts && parts > 0);
    CHECK(dma_queue_total_words() == rom16(rec + 6));                                /* the frame's tiles were queued */
    t = sprite_table();
    if (!(rom8(entry) & 0x80)) {                                                     /* unflipped: first part = origin + entry offset + part delta + 0x80 */
        CHECK(t[0].x == (uint16_t)(cx + (int8_t)rom8(entry + 8) + 0x80 + (int8_t)rom8(rec + 8 + 2)));
        CHECK(t[0].y == (uint16_t)(cy + (int8_t)rom8(entry + 9) + 0x80 + (int8_t)rom8(rec + 8 + 3)));
    }
    sprite_table_finalize(); CHECK(chain_length() == parts);
    sprite_table_dma_queue(); CHECK(sprite_count() == 0);
    /* leaving the visibility box turns the actor into the off-screen handler and releases VRAM */
    gs.actor_origin_x = (int16_t)(gs.actor_origin_x + 4000); object_run_list(&list, &owner);
    CHECK(o->handler == objtype_sprite_actor_offscreen_handler && vram_free_bytes() == free_before);
    gs.actor_origin_x = cx; object_run_list(&list, &owner);                         /* back inside: resources again */
    CHECK(o->handler == objtype_sprite_actor_update && vram_free_bytes() < free_before);
    objtype_sprite_actor_destroy(o, &list, &owner); CHECK(list == 0 && vram_free_bytes() == free_before);
}

static void test_layers(void) {
    unsigned i; const SpriteEntry *t;
    setup();
    /* three layers emitted in order 0x80, 0x90, 0x80: the higher layer is linked first, the sprite chain starts at sprite 0 */
    sprite_layer_begin(0x80); sprite_entry_append(1, 0, 0x100, 1); sprite_entry_append(2, 0, 0x101, 2);
    sprite_layer_begin(0x90); sprite_entry_append(3, 0, 0x102, 3);
    sprite_layer_begin(0x70); sprite_entry_append(4, 0, 0x103, 4); sprite_entry_append(5, 0, 0x104, 5);
    sprite_table_finalize(); t = sprite_table();
    CHECK(chain_length() == 5);
    { unsigned order[5], idx = 0; for (i = 0; i < 5; i++) { order[i] = t[idx].attr - 0x100; idx = t[idx].size_link & 0xFF; }
      CHECK(order[0] == 2 && order[1] == 0 && order[2] == 1 && order[3] == 3 && order[4] == 4); }   /* 0x90 first, then 0x80, then 0x70 */
}

/* streamed variant: first update loads frame 0, the owner's frame mirror stays untouched */
static void test_streamed(void) {
    const uint32_t tpl = 0x0386C6; uint32_t anim = rom32(tpl + 0xC) & 0xFFFFFF, entry, rec;
    OwnerState owner; Object *list = 0, *o; int16_t cx, cy;
    setup(); memset(&owner, 0, sizeof owner); owner.layer = SPRITE_LAYER_DEFAULT; owner.frame_flags = 0x55;
    cx = (int16_t)((int16_t)rom16(anim + ANIM_BOX_X0) / 2 + (int16_t)rom16(anim + ANIM_BOX_X1) / 2);
    cy = (int16_t)((int16_t)rom16(anim + ANIM_BOX_Y0) / 2 + (int16_t)rom16(anim + ANIM_BOX_Y1) / 2);
    gs.actor_origin_x = cx; gs.actor_origin_y = cy;
    anim_tile_range_clear();
    o = object_spawn_to_list(tpl, &list, &owner); CHECK(o && o->data.sprite_actor.frame_current == 0xFFFE);
    object_run_list(&list, &owner);
    entry = o->data.sprite_actor.frame_entry; rec = rom32(entry) & 0xFFFFFF;
    CHECK(entry == anim + ANIM_ENTRIES && sprite_count() == rom16(rec) && owner.frame_flags == 0x55 && gs.actors_drawn == 1);
    objtype_sprite_actor_destroy(o, &list, &owner); CHECK(list == 0);
}

/* the world tick runs the object list once per frame through the frame task */
static void test_world(void) {
    const uint32_t tpl = 0x013B42; uint32_t anim = rom32(tpl + 0xC) & 0xFFFFFF; Object *o;
    setup(); frame_task_reset();
    world_init(0);
    gs.camera_anchor.x = (int16_t)((int16_t)rom16(anim + ANIM_BOX_X0) / 2 + (int16_t)rom16(anim + ANIM_BOX_X1) / 2);
    gs.camera_anchor.y = (int16_t)((int16_t)rom16(anim + ANIM_BOX_Y0) / 2 + (int16_t)rom16(anim + ANIM_BOX_Y1) / 2);
    gs.actor_origin_x = gs.camera_anchor.x; gs.actor_origin_y = gs.camera_anchor.y;
    o = world_spawn(tpl); CHECK(o && *world_list() == o);
    frame_task_run_all();
    CHECK(gs.actors_drawn == 1 && sprite_count() > 0 && gs.engine_ticks == 1);
    gs.engine_paused = 1; sprite_buffer_reset(); frame_task_run_all(); CHECK(sprite_count() == 0);     /* paused: nothing runs */
    CHECK(terrain_segment_count() == 0);
    { TerrainSegment *seg = terrain_segment_alloc(); CHECK(terrain_segment_count() == 1); seg->dead = 1; seg->users = 1;
      gs.engine_paused = 0; frame_task_run_all(); CHECK(terrain_segment_count() == 1);                 /* still in use */
      seg->users = 0; frame_task_run_all(); CHECK(terrain_segment_count() == 0); }
}

int main(void) {
    FILE *f = fopen("gen/rom.bin", "rb"); long n; uint8_t *rom;
    if (!f) { puts("gen/rom.bin missing"); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); rom = malloc((size_t)n);
    if (fread(rom, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f); g_rom = rom; g_rom_len = (size_t)n;
    test_actor(); test_layers(); test_streamed(); test_world();
    printf(failures ? "%d failures\n" : "sprite tests ok\n", failures); return failures != 0;
}
