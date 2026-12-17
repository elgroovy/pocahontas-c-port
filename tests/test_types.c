/* Tests of the simple object types (timer triggers, view region gate) with synthetic templates. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "object/object.h"
#include "object/types/timer_trigger.h"
#include "object/types/view_region_gate.h"
#include "object/types/spawn_group.h"
#include "object/actor_group.h"
#include "object/script.h"
#include "object/types/pad_input_source.h"
#include "input/pad.h"
#include "object/types/moving_surface.h"
#include "object/types/dynamic_box_object.h"
#include "collision/surface.h"
#include "collision/dynamic_box.h"
#include "collision/terrain_segment.h"

const uint8_t *g_rom; size_t g_rom_len;
void hw_vdp_ctrl(uint16_t w) { (void)w; } void hw_vdp_data(uint16_t w) { (void)w; }
static uint8_t pad_hw = 0xFF;
uint8_t hw_read_pad(int p) { (void)p; return pad_hw; } void hw_audio_start(void) {} void hw_audio_send(const uint8_t *b, int n) { (void)b; (void)n; } uint8_t hw_audio_var(uint8_t i) { (void)i; return 0; }
void hw_fatal(const char *m) { printf("fatal: %s\n", m); exit(2); } void hw_frame_done(void) {}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t rom[0x1000];
static void w16(uint32_t a, unsigned v) { rom[a] = (uint8_t)(v >> 8); rom[a + 1] = (uint8_t)v; }
static void w32(uint32_t a, uint32_t v) { w16(a, v >> 16); w16(a + 2, v & 0xFFFF); }
static void tpl(uint32_t at, unsigned type, uint32_t next) { w16(at + 6, type * 20); w32(at + 8, next); }

static int counted;                       /* child type used inside the gate: counts its runs and reports a drawn sprite */
static int counter_update(Object *s, Object **l, OwnerState *o) { (void)s; (void)l; (void)o; counted++; gs.actors_drawn++; return OBJECT_NEXT; }
static void counter_init(Object *s, uint32_t t, OwnerState *o) { (void)o; object_init_header(s, t); }
static const ObjectType counter_type = { counter_update, object_destroy_default, object_suspend_default, object_resume_default, counter_init };

static void test_timer(void) {
    OwnerState owner; Object *list = 0; int i;
    memset(&owner, 0, sizeof owner); memset(&gs, 0, sizeof gs);
    object_system_init(); object_type_register(5, &objtype_timer_trigger);
    tpl(0x40, 5, 0); w32(0x4C, 2); rom[0x50] = 0; rom[0x51] = 3;           /* period 2, no repeat, event 3 */
    object_spawn_to_list(0x40, &list, &owner);
    for (i = 0; i < 2; i++) { object_run_list(&list, &owner); CHECK(!(owner.events & 8) && list); }
    object_run_list(&list, &owner); CHECK((owner.events & 8) && list == 0);   /* fired on the third run (counter below zero), then gone */
    rom[0x50] = 1; owner.events = 0; object_spawn_to_list(0x40, &list, &owner);   /* repeating */
    for (i = 0; i < 3; i++) object_run_list(&list, &owner);
    CHECK((owner.events & 8) && list); owner.events = 0;
    for (i = 0; i < 3; i++) object_run_list(&list, &owner);
    CHECK((owner.events & 8) && list);                                        /* reloaded and fired again */
}

static void test_random_timer(void) {
    OwnerState owner; Object *list = 0; int i;
    memset(&owner, 0, sizeof owner); memset(&gs, 0, sizeof gs);
    object_system_init(); object_type_register(12, &objtype_random_timer_trigger);
    tpl(0x80, 12, 0); w16(0x8C, 4); w16(0x8E, 4); rom[0x90] = 0; rom[0x91] = 0xFF;   /* min == max == 4, no event */
    object_spawn_to_list(0x80, &list, &owner);
    for (i = 0; i < 4; i++) { object_run_list(&list, &owner); CHECK(list); }
    object_run_list(&list, &owner); CHECK(list == 0);
    CHECK(owner.events == 0);                                                 /* negative event bit raises nothing */
}

static void test_gate(void) {
    OwnerState owner; Object *list = 0, *gate;
    memset(&owner, 0, sizeof owner); memset(&gs, 0, sizeof gs);
    object_system_init(); object_type_register(9, &objtype_view_region_gate); object_type_register(1, &counter_type);
    tpl(0xC0, 9, 0); w16(0xCC, 200); w16(0xCE, 200); w16(0xD0, 100); w16(0xD2, 100);   /* camera in (100,200) x (100,200) */
    tpl(0x100, 1, 0);
    gate = object_spawn_to_list(0xC0, &list, &owner);
    object_spawn_to_list(0x100, &gate->data.view_gate.children, &owner);
    gs.camera_x = 0; gs.camera_y = 0; counted = 0;
    object_run_list(&list, &owner); CHECK(counted == 1);                      /* first pass runs the children even though outside (pending) */
    object_run_list(&list, &owner); CHECK(counted == 2);                      /* they drew, so they run once more */
    gs.camera_x = 150; gs.camera_y = 150; object_run_list(&list, &owner); CHECK(counted == 3);
    gs.camera_x = 0; object_run_list(&list, &owner); CHECK(counted == 4);    /* left: one more pass because the last pass drew */
    gate->data.view_gate.drew = 0; object_run_list(&list, &owner); CHECK(counted == 4);   /* nothing drawn: asleep */
    CHECK(gs.actors_drawn >= 1);
    CHECK(gate->handler(gate, &list, &owner) == OBJECT_NEXT);
    CHECK(objtype_view_region_gate.suspend(gate, &list, &owner) == OBJECT_STOP);   /* suspend/resume are plain rts */
}

static int ctrl_runs, script_runs, init_runs, hits_seen; static OwnerState *hit_self, *hit_other;
static void s_ctrl(Object *s, Object **l, OwnerState *o) { (void)s; (void)l; (void)o; ctrl_runs++; }
static void s_state(Object *s, Object **l, OwnerState *o) { (void)s; (void)l; (void)o; script_runs++; }
static void s_init(Object *s, Object **l, OwnerState *o) { (void)s; (void)l; (void)o; init_runs++; }
static void s_hit(OwnerState *me, OwnerState *other) { hit_self = me; hit_other = other; hits_seen++; }

/* actor definition at `def`: group, child template, attr6, attr7, hit event, target groups, response */
static void put_def(uint32_t def, unsigned group, uint32_t child, unsigned event, unsigned targets, uint32_t response) {
    w16(def, group); w32(def + 2, child); rom[def + 6] = 6; rom[def + 7] = 7; rom[def + 8] = (uint8_t)event; w16(def + 0xA, targets); w32(def + 0xC, response);
}
static void put_child(uint32_t at, uint32_t script, uint32_t init) { tpl(at, 2, 0); w32(at + 0xC, script); w32(at + 0x10, init); w32(at + 0x14, 0); }

static void test_actor_groups(void) {
    OwnerState world; Object *list = 0, *g1, *g2; OwnerState *a1, *a2;
    memset(&world, 0, sizeof world); memset(&gs, 0, sizeof gs);
    object_system_init(); actor_groups_reset(); script_registry_clear();
    object_type_register(1, &objtype_spawn_group); object_type_register(2, &objtype_spawn_group_child);
    script_register(0x2000, s_state); script_register(0x2004, s_init); script_register(0x2008 + 0, s_ctrl);
    hit_response_register(0x3000, s_hit);
    put_child(0x300, 0x2000, 0x2004);                                       /* child template; its inline code would be at 0x318 */
    script_register(0x318, s_ctrl);
    put_def(0x200, 1, 0x300, 2, 0x0004, 0x3000);                            /* group 1, hits group 2, has a hit response */
    put_def(0x220, 2, 0x300, 3, 0x0000, 0);                                 /* group 2 */
    tpl(0x100, 1, 0); w32(0x10C, 0x200); w16(0x110, 40); w16(0x112, 50); w16(0x114, 0x8000); w16(0x116, 0x90);
    tpl(0x120, 1, 0); w32(0x12C, 0x220); w16(0x130, 60); w16(0x132, 50); w16(0x134, 0); w16(0x136, 0x80);
    gs.camera_anchor.x = 0; gs.camera_anchor.y = 0;
    g1 = object_spawn_to_list(0x100, &list, &world); g2 = object_spawn_to_list(0x120, &list, &world);
    a1 = g1->data.container.actor; a2 = g2->data.container.actor;
    CHECK(gs.group_count == 2 && init_runs == 2);
    CHECK(a1->x == 40 << 16 && a1->y == 50 << 16 && a1->base_attr == 0x8000 && a1->layer == 0x90 && a1->group_bit == 2 && a2->group_bit == 4);
    CHECK(a1->land_event == 6 && a1->wall_event == 7 && a1->hit_response == 0x3000 && a1->hitbox_last == -1);
    object_run_list(&list, &world);
    CHECK(ctrl_runs == 2 && script_runs == 2 && gs.actor_origin_x == 40);   /* g2 (spawned last) heads the list, so g1 runs last and leaves its position as the origin */
    /* collision: a1's hit box (x 0..10) vs a2's hurt box overlapping it */
    a1->hitbox_last = 0; a1->boxes[0] = 100; a1->boxes[1] = 100; a1->boxes[2] = (uint16_t)((10 << 8) | 10);
    a2->hitbox_last = -1; a2->hurtbox_last = 0; a2->boxes[0] = 105; a2->boxes[1] = 105; a2->boxes[2] = (uint16_t)(((-4) & 0xFF) << 8 | ((-4) & 0xFF));
    object_run_list(&list, &world);
    CHECK(hits_seen == 1 && hit_self == a1 && hit_other == a2 && (a2->events & 8));        /* a2's hit event 3 raised, a1's response ran */
    a2->boxes[0] = 130; hits_seen = 0; object_run_list(&list, &world); CHECK(hits_seen == 0);   /* too far apart */
    /* culling: far from the camera nothing is drawn, so the actor leaves its group and idles */
    gs.camera_x = 3000; object_run_list(&list, &world);
    CHECK(g1->handler == objtype_spawn_group_cull_handler && !a1->in_group);
    gs.camera_x = 0; object_run_list(&list, &world);
    CHECK(g1->handler == objtype_spawn_group_update && a1->in_group);
    /* the never-cull flag keeps it active */
    a1->cull_flags = OWNER_CULL_NEVER; gs.camera_x = 3000; object_run_list(&list, &world); CHECK(g1->handler == objtype_spawn_group_update);
    /* kill request: the group destroys itself on its next pass */
    gs.camera_x = 0;
    object_chain_apply(&list, OBJECT_METHOD_DESTROY, &world);
    CHECK(list == 0 && gs.group_count == 0);
}

static void test_surfaces(void) {
    OwnerState owner; Object *list = 0, *o3, *o10, *ob; Surface *s;
    memset(&owner, 0, sizeof owner); memset(&gs, 0, sizeof gs);
    object_system_init(); surface_lists_reset(); dynamic_boxes_reset(); terrain_segments_reset();
    object_type_register(3, &objtype_moving_surface); object_type_register(10, &objtype_moving_surface_b); object_type_register(11, &objtype_dynamic_box_object);
    tpl(0x400, 3, 0); w32(0x40C, 0x1234); w16(0x410, 8); w16(0x412, 16); w16(0x414, 4); w16(0x416, 2); w32(0x418, 0xAABBCC); rom[0x41C] = 0x12; rom[0x41D] = 0x34;
    tpl(0x440, 10, 0); w16(0x44C, 0x0F0F); w16(0x44E, 5); w16(0x450, 6); w16(0x452, 7); w32(0x454, 0x55);
    tpl(0x480, 11, 0); w16(0x48C, 1); w16(0x48E, 2); w16(0x490, 3); w16(0x492, 4); w16(0x494, 5); w16(0x496, 6);
    gs.actor_origin_x = 100; gs.actor_origin_y = 200;
    o3 = object_spawn_to_list(0x400, &list, &owner); o10 = object_spawn_to_list(0x440, &list, &owner); ob = object_spawn_to_list(0x480, &list, &owner);
    s = o3->data.surface.surface;
    CHECK(surface_count(SURFACE_LIST_A) == 1 && surface_count(SURFACE_LIST_B) == 1 && terrain_segment_count() == 2);
    CHECK(s->shape == 0x1234 && s->ext_x_pos == 8 && s->ext_y_pos == 16 && s->ext_x_neg == 4 && s->ext_y_neg == 2 && s->mask == 0x1234 && s->param == 0xAABBCC);
    CHECK(s->segment->x == 100 && s->segment->y == 200 && s->owner == &owner);
    CHECK(o10->data.surface.surface->mask == 0x0F0F && o10->data.surface.surface->ext_x_neg == 7);
    CHECK(dynamic_box_first() == &ob->data.dynamic_box.node && ob->data.dynamic_box.box[5] == 6);
    gs.actor_origin_x = 110; gs.actor_origin_y = 195; object_run_list(&list, &owner);
    CHECK(s->segment->x == 110 && s->segment->y == 195 && s->dy == 5 && ob->data.dynamic_box.x == 110);       /* dy = old y - new y */
    object_chain_apply(&list, OBJECT_METHOD_SUSPEND, &owner); CHECK(surface_count(SURFACE_LIST_A) == 0 && surface_count(SURFACE_LIST_B) == 1);
    object_run_list(&list, &owner); CHECK(surface_count(SURFACE_LIST_A) == 1);                                    /* resume relinks */
    object_chain_apply(&list, OBJECT_METHOD_DESTROY, &owner);
    CHECK(list == 0 && surface_count(SURFACE_LIST_A) == 0 && surface_count(SURFACE_LIST_B) == 0 && dynamic_box_first() == 0);
    gs.engine_ticks++; terrain_segments_collect(); CHECK(terrain_segment_count() == 0);                          /* dead segments are reclaimed */
}

static void test_pad(void) {
    OwnerState owner; Object *list = 0; Pad p;
    memset(&owner, 0, sizeof owner); memset(&gs, 0, sizeof gs); gs.player_character_id = 1; owner.character_id = 1;
    /* repeat logic: pressed only on the first frame, repeat after twice the period */
    memset(&p, 0, sizeof p); p.repeat_period = 2; p.repeat_counter = 4;
    pad_update_state(&p, PAD_A); CHECK(p.pressed == PAD_A && p.repeat == PAD_A && p.current == PAD_A);
    pad_update_state(&p, PAD_A); CHECK(p.pressed == 0 && p.repeat == 0);
    pad_update_state(&p, PAD_A); pad_update_state(&p, PAD_A); CHECK(p.repeat == 0); pad_update_state(&p, PAD_A); CHECK(p.repeat == PAD_A);   /* counter 4 -> 0 on the 5th frame */
    /* left+right together keep the previous horizontal direction */
    memset(&p, 0, sizeof p); p.repeat_period = 1; p.repeat_counter = 2;
    pad_update_state(&p, PAD_RIGHT); pad_update_state(&p, PAD_LEFT | PAD_RIGHT); CHECK((p.current & (PAD_LEFT | PAD_RIGHT)) == PAD_RIGHT);
    pad_init(3); pad_hw = (uint8_t)~(0x08 | 0x40);                     /* Right + A held (active low bits 3 and 6) */
    pad_poll_all(); CHECK(pad[0].current == (PAD_RIGHT | PAD_A) && pad[0].pressed == (PAD_RIGHT | PAD_A));
    object_system_init(); object_type_register(6, &objtype_pad_input_source);
    tpl(0x500, 6, 0); object_spawn_to_list(0x500, &list, &owner);
    object_run_list(&list, &owner);
    CHECK((owner.events & PAD_RIGHT) && (owner.events & PAD_A) && (owner.events & OWNER_INPUT_FORWARD) && (owner.events & OWNER_INPUT_IDLE));
    owner.base_attr = 0x800; owner.vel_x = 5; pad_poll_all(); object_run_list(&list, &owner);                  /* facing left: right is "back" */
    CHECK((owner.events & OWNER_INPUT_BACK) && !(owner.events & OWNER_INPUT_FORWARD) && !(owner.events & OWNER_INPUT_IDLE));
    owner.input_locked = 1; owner.events = 0; object_run_list(&list, &owner); CHECK((owner.events & 0xFFF) == 0);   /* locked: no input */
    pad_hw = 0xFF;
}

int main(void) {
    g_rom = rom; g_rom_len = sizeof rom;
    test_timer(); test_random_timer(); test_gate(); test_actor_groups(); test_surfaces(); test_pad();
    printf(failures ? "%d failures\n" : "type tests ok\n", failures); return failures != 0;
}
