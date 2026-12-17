/* Object scripts of the main menu (world template 0xA0F4, ROM 0xA148..0xA2CC): after two seconds the cursor sparkle appears and follows the
 * selected line. Shared state with states/main_menu.c: gs.menu_cursor_ready (ready), menu_option (option line), options_page_shown (options page), menu_on_options. */
#include "object/scripts/scripts.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/owner_state.h"
#include "input/pad.h"
#include "game.h"

enum {
    EV0 = OWNER_EVENT_BYTE_BIT(0, 0), TPL_CURSOR = 0xA180, TPL_SPARKLE = 0xA11C,
    ROM_WAIT_CTRL = 0xA148, ROM_WAIT_INIT = 0xA162, ROM_WAIT_STATE = 0xA174, ROM_CURSOR_CTRL = 0xA198, ROM_CURSOR_INIT = 0xA19A, ROM_CURSOR_STATE = 0xA1D2,
    ROM_OPTION_CELLS = 0xA1C6, ROM_NAV_UP = 0xA250, ROM_NAV_DOWN = 0xA256, ROM_NAV_LEFT = 0xA25C, ROM_NAV_RIGHT = 0xA262,
    WAIT_FRAMES = 0x78, START_X = 0x5A, START_Y = 0x7B, OPTIONS_X = 0x5A, OPTIONS_Y = 0x95, INIT_X = 0x5A, INIT_Y = 0x7C,
    PAD_UP_BIT = 0x0100, PAD_DOWN_BIT = 0x0200, PAD_LEFT_BIT = 0x0400, PAD_RIGHT_BIT = 0x0800
};

/* 1/8 of the remaining distance per frame, in 16.16 */
/* eases a coordinate an eighth of the way to its target */
static void ease_towards(int32_t *pos, int16_t target) {
    int16_t diff = (int16_t)(target - (int16_t)(*pos >> 16));
    *pos += (int32_t)((uint32_t)(uint16_t)diff << 16) >> 3;
}

/* ---- wait state (template 0xA130) ---- */
/* ROM 0xA148: wait object controller, moves on to the cursor state when the wait has ended */
static void wait_ctrl(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV0) container_enter_template(self, TPL_CURSOR, o); }
/* ROM 0xA162: wait object init: never culled, starts the frame counter */
static void wait_init(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->cull_flags = OWNER_CULL_NEVER; o->events &= ~EV0; o->work_3 = WAIT_FRAMES; }
/* ROM 0xA174: wait object state script, raises event 0 when the counter runs out */
static void wait_state(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; if (--o->work_3 == 0) o->events |= EV0; }

/* ---- cursor state (template 0xA180) ---- */
/* ROM 0xA198: menu cursor controller, does nothing */
static void cursor_ctrl(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }
/* ROM 0xA19A: menu cursor init: spawns the sparkle, sets the start target and resets the menu flags */
static void cursor_init(Object *self, Object **link, OwnerState *o) {
    (void)link;
    container_spawn_in_list_a(self, TPL_SPARKLE, o);
    o->work_0 = INIT_X; o->work_1 = INIT_Y;
    gs.menu_option = 0; gs.menu_cursor_ready = 0xFF;
}
/* the cursor on the options page */
static void cursor_options_page(OwnerState *o) {
    unsigned i = gs.menu_option; uint16_t p = pad[0].pressed;
    ease_towards(&o->x, (int16_t)(rom8(ROM_OPTION_CELLS + i * 2) * 8 - 8));
    ease_towards(&o->y, (int16_t)(rom8(ROM_OPTION_CELLS + i * 2 + 1) * 8 + 8));
    if (p & PAD_UP_BIT)    gs.menu_option = rom8(ROM_NAV_UP + i);
    if (p & PAD_DOWN_BIT)  gs.menu_option = rom8(ROM_NAV_DOWN + i);
    if (p & PAD_LEFT_BIT)  gs.menu_option = rom8(ROM_NAV_LEFT + i);
    if (p & PAD_RIGHT_BIT) gs.menu_option = rom8(ROM_NAV_RIGHT + i);
}
/* ROM 0xA1D2: menu cursor state script: pad moves between start and options, the cursor eases to its target */
static void cursor_state(Object *self, Object **link, OwnerState *o) {
    uint16_t p = pad[0].pressed; (void)self; (void)link;
    if (gs.options_page_shown) { cursor_options_page(o); return; }
    if (!gs.menu_on_options) {
        o->work_0 = START_X; o->work_1 = START_Y;
        if (p & PAD_DOWN_BIT) { o->events |= EV0; gs.menu_on_options = 0xFF; }
    } else {
        o->work_0 = OPTIONS_X; o->work_1 = OPTIONS_Y;
        if (p & PAD_UP_BIT) { o->events |= EV0; gs.menu_on_options = 0; }
    }
    ease_towards(&o->x, (int16_t)o->work_0);
    ease_towards(&o->y, (int16_t)o->work_1);
}

void objscripts_register_menu(void) {
    script_register(ROM_WAIT_CTRL, wait_ctrl); script_register(ROM_WAIT_INIT, wait_init); script_register(ROM_WAIT_STATE, wait_state);
    script_register(ROM_CURSOR_CTRL, cursor_ctrl); script_register(ROM_CURSOR_INIT, cursor_init); script_register(ROM_CURSOR_STATE, cursor_state);
}
