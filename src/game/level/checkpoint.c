/* Checkpoint signs, the save block at RAM -0x6CE0, the burst of leaves that answers a sign and the two ways Pocahontas enters a level. */
#include "level/checkpoint.h"
#include "level/level_hints.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "gfx/dma.h"
#include "gfx/palette.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "object/world.h"
#include "object/script.h"
#include "object/owner_motion.h"
#include "object/types/spawn_group.h"
#include "object/scripts/scripts.h"
#include "player/player.h"
#include "audio_ctl.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    ROM_SIGN_LISTS = 0x42384,            /* per level: {template, x, y, number} records ended by a negative long */
    LEVEL_TAG = 0x55,                    /* added to the level index in the save's level byte */
    ROM_SINE = 0xBD0AE, ROM_LEAF_SETS = 0x43F48, SET_TABLE_SIZE = 0x14, LEAF_SETS = 3, BURST_LEAVES = 30, BURST_PRIORITY = 0x8000,
    BURST_LAYER = 0xF0, PALETTE_SLOT = 1, SOUND_CHECKPOINT = 0x31, NONE = 0xFFFF,
    TPL_SIGN_IDLE = 0x4246E, TPL_SIGN_NEAR = 0x424E6, TPL_SPRITE_LEAVES_A = 0x424C2, TPL_SPRITE_LEAVES_B = 0x4253A,
    TPL_WALK_IN_GROUP = 0x37760, TPL_LEAVES_GROUP = 0x37620, TPL_PLAYER_APPEAR = 0x376A8, TPL_PLAYER_WALK_IN = 0x377E8,
    TPL_PLAYER_WALK_A = 0x378BA, TPL_PLAYER_WALK_B = 0x37950, TPL_PLAYER_PLAYING = 0x37A7A,
    TPL_SPRITE_APPEAR = 0x3772A, TPL_CAMERA_APPEAR = 0x3773E, TPL_SPRITE_WALK_IN = 0x37882, TPL_CAMERA_WALK_IN = 0x378AC,
    TPL_TIMER_WALK_IN = 0x3789A, TPL_SPRITE_WALK_A = 0x37928, TPL_SPRITE_WALK_B = 0x379CA,
    SCRIPT_GROUP_END = 0x77524, WALK_SPEED = 0x20000, WALK_BRAKE = 0x2400, PLAYER_STANDING = 1, GROUP_CHARACTER = 0x7F
};

/* ---- the save block ---- */

/* ROM 0x42588 player_state_save */
static void save(void) {
    SaveBlock *s = &gs.saved; unsigned i; uint32_t done = 0;
    if (!player.object) return;
    s->glide_charges = gs.glide_charges;
    s->x = player.object->x; s->y = player.object->y;
    s->player_flags = gs.player_flags;
    s->meeko_items_count = gs.meeko_items_count;
    s->meeko_items_taken = gs.meeko_items_taken;
    s->wind_waypoint_cursor = gs.wind_waypoint_cursor;
    s->wind_waypoint = gs.wind_waypoint;
    s->collected_pieces = gs.collected_pieces;
    s->lives = gs.lives;
    if (gs.meeko_actor) { s->meeko_x = gs.meeko_actor->x; s->meeko_y = gs.meeko_actor->y; }
    for (i = 0; i < HINT_COUNT; i++) done = (done << 1) | (gs.hints[i].done ? 1u : 0u);
    s->hints_done = done;
}

/* ROM 0x42608: Meeko is put where Pocahontas is, not where Meeko was saved */
void checkpoint_restore(void) {
    const SaveBlock *s = &gs.saved; int i; uint32_t done = s->hints_done;
    if (!player.object) return;
    gs.glide_charges = s->glide_charges;
    player.object->x = s->x; player.object->y = s->y;
    gs.player_flags = s->player_flags;
    gs.meeko_items_count = s->meeko_items_count;
    gs.meeko_items_taken = s->meeko_items_taken;
    gs.wind_waypoint_cursor = s->wind_waypoint_cursor;
    gs.wind_waypoint = s->wind_waypoint;
    gs.collected_pieces = s->collected_pieces;
    gs.lives = s->lives;
    if (gs.meeko_actor) { gs.meeko_actor->x = s->x; gs.meeko_actor->y = s->y; }
    for (i = HINT_COUNT - 1; i >= 0; i--, done >>= 1) gs.hints[i].done = (done & 1) ? 0xFF : 0;
}

/* ---- the burst of leaves (ROM 0x438FA) ---- */

typedef struct BurstLeaf {
    uint32_t angle, radius, growth, speed, accel;
    int32_t  rise, rise_accel;
    int16_t  x, y;
    int32_t  y_long;
    uint16_t tiles;
    uint8_t  dead, frame, delay;
} BurstLeaf;
typedef struct BurstTask { FrameTask base; uint16_t tiles[LEAF_SETS]; BurstLeaf leaves[BURST_LEAVES]; } BurstTask;

/* ROM 0x43A76, 0x43AD4 */
static void burst_task(FrameTask *task) {
    BurstTask *t = (BurstTask *)task; unsigned i, alive = 0, j, k;
    if (gs.engine_paused || !player.object) return;
    sprite_layer_begin(BURST_LAYER);
    for (i = 0; i < BURST_LEAVES; i++) {
        BurstLeaf *l = &t->leaves[i]; uint16_t a; int16_t x, y, radius;
        if (l->dead) continue;
        alive++;
        if (--l->delay == 0) { l->delay = 3; if (++l->frame >= 5) l->frame = 0; }
        l->speed += l->accel; l->angle += l->speed;
        l->radius += l->growth;
        l->rise += l->rise_accel;
        l->y_long -= l->rise;
        a = (uint16_t)(l->angle >> 16); radius = (int16_t)(l->radius >> 16);
        l->x = (int16_t)(player.object->x >> 16);
        y = (int16_t)(((int32_t)(int16_t)rom16(ROM_SINE + (a & 0x7FE)) * radius) >> 16);
        x = (int16_t)(((int32_t)(int16_t)rom16(ROM_SINE + ((a + 0x200) & 0x7FE)) * radius) >> 16);
        y = (int16_t)((y >> 2) + (int16_t)(l->y_long >> 16));
        x = (int16_t)(x + l->x - gs.camera_x);
        y = (int16_t)(y - gs.camera_y);
        if (x < 0 || y < 0 || (uint16_t)x > 0x148 || (uint16_t)y > 0xE8) { l->dead = 0xFF; continue; }
        sprite_entry_append((uint16_t)(y + 0x78), 0, (uint16_t)((uint16_t)((l->tiles >> 5) + l->frame) | gs.hud_palette), (uint16_t)(x + 0x78));
    }
    if (alive) return;
    for (j = 0; j < LEAF_SETS; j++) {                                    /* ROM 0x43D48 */
        for (k = 0; k < j && t->tiles[k] != t->tiles[j]; k++) { }
        if (k == j && t->tiles[j] != NONE) vram_block_free(t->tiles[j]);
    }
    palette_set_release(PALETTE_SLOT);
    frame_task_unregister(task);
}

/* ROM 0x438FA: thirty leaves swirl up around Pocahontas */
static void burst_start(void) {
    BurstTask *t; uint16_t tiles[LEAF_SETS]; uint16_t spare = NONE; unsigned i;
    if (!player.object) return;
    for (i = 0; i < LEAF_SETS; i++) {                                    /* ROM 0x43D8C: one piece per colour */
        uint32_t chunk = rom32(ROM_LEAF_SETS + i * SET_TABLE_SIZE), size = rom32(chunk + 4);
        int32_t at = vram_block_alloc((uint16_t)size);
        tiles[i] = (uint16_t)at;
        if (at == VRAM_NONE) continue;
        spare = tiles[i];
        dma_queue_add_bytes(DMA_VRAM, tiles[i], g_rom + chunk + 8, (uint16_t)(size / 2));
    }
    if (spare == NONE) return;
    for (i = 0; i < LEAF_SETS; i++) if (tiles[i] == NONE) tiles[i] = spare;
    if (gs.sfx_enabled) audio_effect_play(SOUND_CHECKPOINT);
    palette_set_acquire(PALETTE_SLOT, 0);
    t = (BurstTask *)frame_task_register(sizeof *t, BURST_PRIORITY, burst_task);
    if (!t) return;
    for (i = 0; i < LEAF_SETS; i++) t->tiles[i] = tiles[i];
    for (i = 0; i < BURST_LEAVES; i++) {
        unsigned n = BURST_LEAVES - 1 - i;                               /* the original counts down */
        BurstLeaf *l = &t->leaves[i];
        l->y_long = player.object->y;
        l->angle = (uint32_t)(n * 0x444u) << 12;
        l->speed = (uint32_t)(random_below(0x147B) + 0x147A) << 8;
        l->accel = (uint32_t)(random_below(0x700) + 0x100) << 4;
        l->radius = (uint32_t)(random_below(0x10) + 0x10) << 16;
        l->growth = (uint32_t)(random_below(0xE0) + 0x20) << 8;
        l->rise_accel = (int32_t)((uint32_t)(random_below(0x60) + 0x20) << 4);
        l->rise = (int32_t)((uint32_t)(random_below(0x60) + 0x20) << 8);
        l->frame = (uint8_t)(n % 5);
        l->delay = (uint8_t)(n % 3 + 1);
        l->tiles = t->tiles[n % 3];
    }
}

/* ---- the signs (groups spawned from the level's list) ---- */

/* ROM 0x426CA, 0x426E0: raises the near event while Pocahontas is at the sign */
static void note_near(OwnerState *o) {
    int16_t dx, dy;
    o->events &= ~(uint32_t)EV(0, 0);
    if (!player.object) return;
    dx = (int16_t)((int16_t)(player.object->x >> 16) - (int16_t)(o->x >> 16)); if (dx < 0) dx = (int16_t)-dx;
    dy = (int16_t)((int16_t)(player.object->y >> 16) - (int16_t)(o->y >> 16)); if (dy < 0) dy = (int16_t)-dy;
    if (dx <= 8 && dy <= 0x4B) o->events |= EV(0, 0);
}
/* the sign is beyond the saved checkpoint */
static int sign_is_new(const OwnerState *o) { return (int8_t)(o->target_groups & 0xFF) > (int8_t)gs.checkpoint_id; }

static void idle(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }          /* ROM 0x42420 */
static void sign_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->character_id = GROUP_CHARACTER; }   /* ROM 0x42422 */
static void sign_idle_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x42486 */
    (void)link; if (o->events & EV(0, 0)) { o->initial_frame = 0; container_enter_template(self, TPL_SIGN_NEAR, o); }
}
static void sign_idle_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x424A0 */
    (void)link; if (sign_is_new(o)) container_spawn_in_list_a(self, TPL_SPRITE_LEAVES_A, o);
}
static void sign_idle_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x424D6 */
    (void)self; (void)link; if (sign_is_new(o)) note_near(o);
}
/* ---- template 0x4242A (unreached): a further figure of the sign ---- */
static void sign_wait_ctrl(Object *self, Object **link, OwnerState *o) {                               /* ROM 0x42442 */
    (void)link; if (o->events & EV(1, 5)) { o->initial_frame = 0; container_enter_template(self, TPL_SIGN_IDLE, o); }
}
static void sign_wait_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->events &= ~(uint32_t)EV(1, 5); }   /* ROM 0x4245E */
static void sign_wait_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->events |= EV(1, 5); }            /* ROM 0x42466 */

static void sign_near_ctrl(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x424FE */
    (void)link; if (!(o->events & EV(0, 0))) { o->initial_frame = 0; container_enter_template(self, TPL_SIGN_IDLE, o); }
}
static void sign_near_init(Object *self, Object **link, OwnerState *o) {                                  /* ROM 0x42518 */
    (void)link; if (sign_is_new(o)) container_spawn_in_list_a(self, TPL_SPRITE_LEAVES_B, o);
}
/* ROM 0x4254E: reaching a sign with a higher number saves (the used flag is byte +0xA of the actor, the high byte of target_groups) */
static void sign_near_state(Object *self, Object **link, OwnerState *o) {
    note_near(o);
    if (o->target_groups & 0xFF00) return;
    save();
    script_run(SCRIPT_GROUP_END, self, link, o);
    burst_start();
    o->target_groups |= 0xFF00;
    gs.checkpoint_id = (uint8_t)(o->target_groups & 0xFF);
}

/* ROM 0x42324 */
void checkpoint_setup(unsigned level_index) {
    uint32_t p = rom32(ROM_SIGN_LISTS + level_index * 4);
    for (; !(rom32(p) & 0x80000000u); p += 10) {
        Object *g = world_spawn(rom32(p));
        OwnerState *a;
        if (!g) continue;
        a = g->data.container.actor;
        a->x = (int32_t)(((uint32_t)rom16(p + 4) << 16) | ((uint32_t)a->x & 0xFFFF));
        a->y = (int32_t)(((uint32_t)rom16(p + 6) << 16) | ((uint32_t)a->y & 0xFFFF));
        a->target_groups = (uint16_t)(rom16(p + 8) & 0xFF);
    }
    if ((uint8_t)(level_index + LEVEL_TAG) == gs.checkpoint_level) return;
    gs.checkpoint_level = (uint8_t)(level_index + LEVEL_TAG);
    gs.checkpoint_id = 0xFF;
    save();
}

/* ---- level entrances ---- */

static void entrance_group_ctrl(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x37660, 0x377A0 */
    if (o->events & EV(1, 5)) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void entrance_group_init(Object *self, Object **link, OwnerState *o) {                             /* ROM 0x37670, 0x377B0 */
    (void)self; (void)link; o->state_id = 0; o->cull_flags = OWNER_CULL_NEVER; o->events &= ~(uint32_t)EV(1, 5);
}
/* once Pocahontas stands, sends her into the entrance state and ends */
static void send_player(OwnerState *o, uint32_t tpl) {
    if (!player.object || player.object->state_id != PLAYER_STANDING) return;
    player.next_state_tpl = tpl;
    player.object->events |= EV(0, 6);
    o->events |= EV(1, 5);
}
static void leaves_group_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; send_player(o, TPL_PLAYER_APPEAR); }     /* ROM 0x37684 */
static void walk_group_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; send_player(o, TPL_PLAYER_WALK_IN); }     /* ROM 0x377C4 */

static void appear_ctrl(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x376C0, 0x3774C */
    (void)link;
    if (!(o->events & EV(1, 2))) return;
    o->events &= ~(uint32_t)EV(0, 6);
    o->initial_frame = 0;
    container_enter_template(self, TPL_PLAYER_PLAYING, o);
}
static void appear_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x376E8 */
    (void)link;
    o->events &= ~(uint32_t)EV(1, 2);
    burst_start();
    container_spawn_in_list_a(self, TPL_CAMERA_APPEAR, o);
    container_spawn_in_list_a(self, TPL_SPRITE_APPEAR, o);
}

static void walk_in_ctrl(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x37800 */
    (void)link; if (o->events & EV(1, 3)) { o->initial_frame = 0; container_enter_template(self, TPL_PLAYER_WALK_A, o); }
}
/* walking speed in the direction she faces */
static void set_walk_speed(OwnerState *o) { o->vel_x = (o->base_attr & 0x800) ? -WALK_SPEED : WALK_SPEED; }
static void walk_in_init(Object *self, Object **link, OwnerState *o) {                                    /* ROM 0x3781C */
    (void)link;
    o->state_id = 0;
    o->events &= ~(uint32_t)(EV(0, 6) | EV(1, 3));
    set_walk_speed(o);
    container_spawn_in_list_a(self, TPL_CAMERA_WALK_IN, o);
    container_spawn_in_list_a(self, TPL_SPRITE_WALK_IN, o);
    container_spawn_in_list_a(self, TPL_TIMER_WALK_IN, o);      /* 50 frames: ends the walk in */
}
static void walk_in_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; player_move_standing(o); }   /* ROM 0x37896 */

static void walk_a_ctrl(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x378D2 */
    (void)link; if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_PLAYER_WALK_B, o); }
}
static void walk_a_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x378EE */
    (void)link;
    o->state_id = 0; o->events &= ~(uint32_t)EV(1, 2);
    set_walk_speed(o);
    container_spawn_in_list_a(self, TPL_SPRITE_WALK_A, o);
}
static void walk_slow_state(Object *self, Object **link, OwnerState *o) {                                 /* ROM 0x3793C, 0x379DE */
    (void)self; (void)link;
    owner_approach(o, &o->vel_x, 0, WALK_BRAKE, 1);
    player_move_standing(o);
}
static void walk_b_ctrl(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x37968, 0x379F2 */
    (void)link;
    if (o->events & EV(1, 2)) player_probe_move(o, 5, 0);
    if (o->events & EV(1, 2)) { o->initial_frame = 0; container_enter_template(self, TPL_PLAYER_PLAYING, o); }
}
static void walk_b_init(Object *self, Object **link, OwnerState *o) {                                     /* ROM 0x37990 */
    (void)link;
    o->state_id = 0; o->events &= ~(uint32_t)EV(1, 2);
    set_walk_speed(o);
    container_spawn_in_list_a(self, TPL_SPRITE_WALK_B, o);
}

/* ROM 0x37752 */
void level_entrance_walk_in(void) { world_spawn(TPL_WALK_IN_GROUP); }
/* ROM 0x37612 */
void level_entrance_leaves(void)  { world_spawn(TPL_LEAVES_GROUP); }

void objscripts_register_checkpoint(void) {
    static const struct { uint32_t addr; void (*fn)(Object *, Object **, OwnerState *); } scripts[] = {
        { 0x42420, idle }, { 0x42422, sign_init }, { 0x42486, sign_idle_ctrl }, { 0x424A0, sign_idle_init }, { 0x424D6, sign_idle_state },
        { 0x42442, sign_wait_ctrl }, { 0x4245E, sign_wait_init }, { 0x42466, sign_wait_state },
        { 0x424FE, sign_near_ctrl }, { 0x42518, sign_near_init }, { 0x4254E, sign_near_state },
        { 0x37660, entrance_group_ctrl }, { 0x37670, entrance_group_init }, { 0x37684, leaves_group_state },
        { 0x377A0, entrance_group_ctrl }, { 0x377B0, entrance_group_init }, { 0x377C4, walk_group_state },
        { 0x376C0, appear_ctrl }, { 0x376E8, appear_init },
        { 0x37800, walk_in_ctrl }, { 0x3781C, walk_in_init }, { 0x37896, walk_in_state },
        { 0x378D2, walk_a_ctrl }, { 0x378EE, walk_a_init }, { 0x3793C, walk_slow_state },
        { 0x37968, walk_b_ctrl }, { 0x37990, walk_b_init }, { 0x379DE, walk_slow_state }
    };
    unsigned i;
    for (i = 0; i < sizeof scripts / sizeof scripts[0]; i++) script_register(scripts[i].addr, scripts[i].fn);
}
