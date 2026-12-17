#include <string.h>
#include "player/player.h"
#include "core/frame_task.h"
#include "gfx/dma.h"
#include "gfx/sprite.h"
#include "gfx/vram.h"
#include "input/pad.h"
#include "object/object.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "game.h"

enum { ROM_PLAYER_TEMPLATE = 0x37286, ROM_HEALTH_TILES = 0x4D4E, HEALTH_FRAME_STRIDE = 0x200, HEALTH_FIRST_FRAME = 0x1200, HEALTH_ICON_BYTES = 0x200,
       HUD_X = 0x88, HUD_SIZE = 0x0F, HUD_Y = 0x190, HUD_PRIORITY = 0x8000 };

PlayerVars player;

/* ROM 0x37442: the player's own pad reading (same derived bits as pad_input_source). */
void player_read_pad(OwnerState *o) {
    uint32_t word, control;
    if (o->character_id != gs.player_character_id) { o->events &= 0xFFFF8000u; return; }
    if (!o->input_locked) o->events &= 0xFFFFF000u;
    word = (uint32_t)(((pad[0].current & 0xFF00) | (pad[0].pressed & 0x00FF)) & 0xFFFF);
    if (o->input_locked) word &= 0xFFFFF000u;
    o->events |= word;
    o->events &= 0xFFFF8FFFu;
    if (o->vel_x == 0) o->events |= OWNER_INPUT_IDLE;
    control = o->events;
    if (o->base_attr & 0x800) {
        if (control & PAD_RIGHT) o->events |= OWNER_INPUT_BACK;
        if (control & PAD_LEFT)  o->events |= OWNER_INPUT_FORWARD;
    } else {
        if (control & PAD_RIGHT) o->events |= OWNER_INPUT_FORWARD;
        if (control & PAD_LEFT)  o->events |= OWNER_INPUT_BACK;
    }
}

/* ROM 0x372DA frame_task_0372DA: the health flower icon. Its tiles (one of 9 poses) are transferred when the health changes. */
static void health_icon_task(FrameTask *t) {
    (void)t;
    if (player.health & 0x80) return;                                       /* 0xFF: hidden */
    if (player.health != player.health_shown) {
        player.health_shown = player.health;
        dma_queue_add_bytes(DMA_VRAM, player.hud_vram,
                            g_rom + ROM_HEALTH_TILES + HEALTH_FIRST_FRAME + (unsigned)(8 - player.health) * HEALTH_FRAME_STRIDE, HEALTH_ICON_BYTES / 2);
    }
    sprite_entry_append(HUD_Y, HUD_SIZE, (uint16_t)((player.hud_vram >> 5) | gs.hud_palette | HUD_PRIORITY), HUD_X);
}

void player_create(uint32_t hook_a, uint32_t hook_b, int x, int y, uint16_t attr) {      /* ROM 0x370AA */
    Object *o;
    int32_t v;
    { uint32_t lines = player.trigger_lines;                 /* -0x6CA8 is set by the level before this and is not touched here */
      memset(&player, 0, sizeof player);
      player.trigger_lines = lines; }
    player.level_hook_a = hook_a; player.level_hook_b = hook_b;
    player.underwater = 0; gs.pause_requested = 0; gs.player_created = 1;
    o = world_spawn(ROM_PLAYER_TEMPLATE);
    player.object = o->data.container.actor;
    player.object->base_attr |= attr;
    player.object->x = (int32_t)(((uint32_t)(uint16_t)x << 16) | ((uint32_t)player.object->x & 0xFFFF));
    player.object->y = (int32_t)(((uint32_t)(uint16_t)y << 16) | ((uint32_t)player.object->y & 0xFFFF));
    player.health = 0xFF; player.health_shown = 0xFF; player.helper_kind = 0xFF;
    player.lives_at_start = gs.lives;
    gs.player_character_id = 1; gs.player_character_shown = 1;
    v = vram_block_alloc(0x200);
    player.hud_vram = (uint16_t)v;
    dma_queue_add_bytes(DMA_VRAM, player.hud_vram, g_rom + ROM_HEALTH_TILES, 0x100);
    frame_task_register(sizeof(FrameTask), 0x8000, health_icon_task);
}
