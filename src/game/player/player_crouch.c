/* The crouch state (template 0x3C178): the parts of its controller (0x3C190) and init script (0x3C27E) the state generator leaves as tails. */
#include "player/player.h"
#include "player/player_states.h"
#include "collision/slope_query.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)
enum {
    ROM_CROUCH_CTRL_TAIL = 0x3C190, ROM_CROUCH_INIT_TAIL = 0x3C27E, TPL_CROUCH_SPRITE = 0x3C34C,
    TPL_C7D0 = 0x3C7D0, TPL_C760 = 0x3C760, TPL_C5D0 = 0x3C5D0, TPL_C8BE = 0x3C8BE, TPL_C3E4 = 0x3C3E4, TPL_AIR = 0x3EFCC, TPL_C840 = 0x3C840,
    EV_ZONE_BIT = 22, HEAD_CHECK_HEIGHT = 0x48, DEEP_CHECK_HEIGHT = 0xD4, CLEARANCE_MAX = 0x18, CLEARANCE_MIN = 0x0A, HOP_VELOCITY = 0xD40000,
    PLAYER_FLAG_SECOND_ACTION = 2, HEALTH_HIDDEN = 0xFF
};

/* ROM 0x3C190 */
static void crouch_ctrl_tail(Object *self, Object **link, OwnerState *o) {
    (void)link;
    #define GO(tpl) do { container_enter_template(self, (tpl), o); return; } while (0)
    if (player.sign_message_open) { if (o->events & EV(3, 6)) GO(TPL_C7D0); }
    else if (o->events & EV(3, 6)) GO(TPL_C760);
    if ((gs.player_flags & PLAYER_FLAG_SECOND_ACTION) && (o->events & EV(2, 4))) GO(TPL_C5D0);
    if (!(o->events & 0x400200u)) GO(TPL_C8BE);
    if ((o->events & 0x200200u) == 0x200200u) GO(TPL_C3E4);
    if (!(o->events & EV(2, 7))) GO(TPL_AIR);
    if (o->events & EV(2, 5)) GO(TPL_C840);
    #undef GO
}

/* ROM 0x3C27E: when crouching at an edge with room for a short hop (ground continues 10..24 px ahead) and open air below, hop down */
static int level_has_slope(int16_t x, int16_t y, int16_t height) {
    SlopeBest best;
    slope_best_init(&best);
    collision_slope_tree_query(&best, gs.level_data_a, x, (int16_t)(y + 2), 1, height);
    return best.seg != 0;
}
/* ROM 0x3C27E: crouch init: hops into a crawl space when the clearance fits, spawns the crouch sprite */
static void crouch_init_tail(Object *self, Object **link, OwnerState *o) {
    int16_t ahead, behind, x = (int16_t)(o->x >> 16), y = (int16_t)(o->y >> 16);
    (void)link;
    player_event_zone_update(o, EV_ZONE_BIT);
    player_chain_extents(o, &ahead, &behind);
    if (ahead <= CLEARANCE_MAX && ahead >= CLEARANCE_MIN && !(o->ground_ref >> 24) &&
        !level_has_slope(x, y, HEAD_CHECK_HEIGHT) && level_has_slope(x, y, DEEP_CHECK_HEIGHT)) {
        o->vel_y = HOP_VELOCITY;
        if (player_trigger_line_find(o, 0x18, 0)) o->events |= EV(1, 5);
    }
    o->events &= ~(uint32_t)EV(0, 0);
    o->vel_y = 0;
    container_spawn_in_list_a(self, TPL_CROUCH_SPRITE, o);
    player.health = HEALTH_HIDDEN;
}

void objscripts_register_player_crouch(void) {
    script_register(ROM_CROUCH_CTRL_TAIL, crouch_ctrl_tail);
    script_register(ROM_CROUCH_INIT_TAIL, crouch_init_tail);
}
