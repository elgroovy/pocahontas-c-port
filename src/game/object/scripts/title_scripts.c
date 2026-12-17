/* Object scripts of the title screen (world template 0xAC40): the "Pocahontas" title letters fly in as a chain of container states. Every
 * state template (0xAC68, 0xACE8, 0xAD8C, 0xAE96, 0xAF7C, 0xB080, 0xB11C) has a controller (waits for event bit 2 of byte 0 or 1 of the actor's
 * events and then enters the next template), an init script (spawns the sprite actors of the state, sets the motion) and a state script (motion).
 * Notes on the original code: `movea.l $C(a1),a2; clr.w $5A(a2)` in the controllers dereferences the cull flag long (0x80xxxxxx, a null pointer
 * on the 24 bit bus) and only writes to ROM: it has no effect and is not reproduced. */
#include "object/scripts/scripts.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/owner_state.h"
#include "game.h"

enum {
    ROM_SINE_TABLE = 0xBD0AE, SINE_INDEX_MASK = 0x7FE,
    EV0 = OWNER_EVENT_BYTE_BIT(0, 2), EV1 = OWNER_EVENT_BYTE_BIT(1, 2),
    TPL_STATE_B = 0xACE8, TPL_STATE_C = 0xAD8C, TPL_STATE_D = 0xAE96, TPL_STATE_E = 0xAF7C, TPL_STATE_F = 0xB080, TPL_STATE_G = 0xB11C,
    TPL_MARK_A = 0xACBC, TPL_MARK_B = 0xAD4A, TPL_MARK_C1 = 0xAE22, TPL_MARK_C2 = 0xAE36, TPL_MARK_C3 = 0xAE4A,
    TPL_MARK_D1 = 0xAF14, TPL_MARK_D2 = 0xAF28, TPL_MARK_D3 = 0xAF3C, TPL_MARK_E1 = 0xB00C, TPL_MARK_E2 = 0xB020, TPL_MARK_E3 = 0xB034,
    TPL_MARK_F = 0xB0E6, TPL_MARK_G = 0xB14E,
    ROM_SCRIPT_A_CTRL = 0xAC80, ROM_SCRIPT_A_INIT = 0xAC9A, ROM_SCRIPT_A_STATE = 0xACD0,
    ROM_SCRIPT_B_CTRL = 0xAD00, ROM_SCRIPT_B_INIT = 0xAD1C, ROM_SCRIPT_B_STATE = 0xAD5E,
    ROM_SCRIPT_C_CTRL = 0xADA4, ROM_SCRIPT_C_INIT = 0xADCC, ROM_SCRIPT_C_STATE = 0xAE5E,
    ROM_SCRIPT_D_CTRL = 0xAEAE, ROM_SCRIPT_D_INIT = 0xAECA, ROM_SCRIPT_D_STATE = 0xAF50,
    ROM_SCRIPT_E_CTRL = 0xAF94, ROM_SCRIPT_E_INIT = 0xAFBC, ROM_SCRIPT_E_STATE = 0xB048,
    ROM_SCRIPT_F_CTRL = 0xB098, ROM_SCRIPT_F_INIT = 0xB0B4, ROM_SCRIPT_F_STATE = 0xB0FA,
    ROM_SCRIPT_G_CTRL = 0xB134, ROM_SCRIPT_G_INIT = 0xB136, ROM_SCRIPT_G_STATE = 0xB162,
    FIX_ONE = 0x10000, X_LIMIT = 0x190
};

/* word of the sine table (ROM 0xBD0AE) */
static int16_t sine(uint16_t phase) { return (int16_t)rom16(ROM_SINE_TABLE + (phase & SINE_INDEX_MASK)); }

/* ROM 0xAE88 / 0xB072: the event stays raised only when the counter reached zero */
static void countdown_event(OwnerState *o) { if (--o->work_0 != 0) o->events &= ~EV1; }

/* ---- state A (0xAC68): the first marker slides in from the left ---- */
/* ROM 0xAC80: title letters, phase A controller: enters phase B on event 0 */
static void ctrl_a(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV0) container_enter_template(self, TPL_STATE_B, o); }
/* ROM 0xAC9A: phase A init: spawns its sprite, never culled */
static void init_a(Object *self, Object **link, OwnerState *o) { (void)link; container_spawn_in_list_a(self, TPL_MARK_A, o); o->events &= ~EV0; o->cull_flags = OWNER_CULL_NEVER; }
/* ROM 0xACD0: phase A state: slides right 12 pixels per frame until x passes 0 */
static void state_a(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; o->x += 12 * FIX_ONE; if (o->x > 0) o->events |= EV0; }

/* ---- state B (0xACE8): decelerating slide with a rising arc ---- */
/* ROM 0xAD00: phase B controller: enters phase C on event 1 */
static void ctrl_b(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV1) container_enter_template(self, TPL_STATE_C, o); }
/* ROM 0xAD1C: phase B init: spawns its sprite and sets the starting velocity */
static void init_b(Object *self, Object **link, OwnerState *o) {
    (void)link; container_spawn_in_list_a(self, TPL_MARK_B, o);
    o->events &= ~EV1; o->vel_y = 3 * FIX_ONE; o->vel_x = 12 * FIX_ONE;
}
/* ROM 0xAD5E: phase B state: decelerates on both axes while moving */
static void state_b(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->vel_x -= 0x8000; if (o->vel_x < 0) o->vel_x = 0;
    o->x += o->vel_x;
    o->vel_y -= 0x2000; if (o->vel_y < 0) o->vel_y = 0;
    o->y -= o->vel_y;
}

/* ---- states C, D, E: three bobbing groups of markers; each waits for its counter ---- */
/* the motion the three wave states share: bob on a sine while sliding right */
static void wave_state(OwnerState *o, uint16_t phase_step, int shift) {
    int32_t s;
    o->work_1 = (uint16_t)(o->work_1 + phase_step);
    s = (int32_t)sine(o->work_1) * 2;
    if (shift) s *= 2;
    o->y -= s;
    o->x += 0xE000;
}
/* ROM 0xADA4 / 0xAF94: the controller two phases share: counts event 1 down, then enters the next template */
static void ctrl_counted(Object *self, OwnerState *o, uint32_t next) {
    if (o->events & EV1) countdown_event(o);
    if (o->events & EV1) container_enter_template(self, next, o);
}
/* ROM 0xADA4: phase C controller: enters phase D after its counted waves */
static void ctrl_c(Object *self, Object **link, OwnerState *o) { (void)link; ctrl_counted(self, o, TPL_STATE_D); }
/* ROM 0xADCC: phase C init: spawns three sprites, sets the wave count and phase */
static void init_c(Object *self, Object **link, OwnerState *o) {
    (void)link;
    container_spawn_in_list_a(self, TPL_MARK_C1, o); container_spawn_in_list_a(self, TPL_MARK_C2, o); container_spawn_in_list_a(self, TPL_MARK_C3, o);
    o->work_0 = 4; o->events &= ~EV1; o->work_1 = 0xFE00;
}
/* ROM 0xAE5E: phase C state: wave motion */
static void state_c(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; wave_state(o, 0x2A, 0); }

/* ROM 0xAEAE: phase D controller: enters phase E on event 1 */
static void ctrl_d(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV1) container_enter_template(self, TPL_STATE_E, o); }
/* ROM 0xAECA: phase D init: spawns three sprites */
static void init_d(Object *self, Object **link, OwnerState *o) {
    (void)link;
    container_spawn_in_list_a(self, TPL_MARK_D1, o); container_spawn_in_list_a(self, TPL_MARK_D2, o); container_spawn_in_list_a(self, TPL_MARK_D3, o);
    o->events &= ~EV1;
}
/* ROM 0xAF50: phase D state: wave motion, second variant */
static void state_d(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; wave_state(o, 0x2C, 1); }

/* ROM 0xAF94: phase E controller: enters phase F after its counted waves */
static void ctrl_e(Object *self, Object **link, OwnerState *o) { (void)link; ctrl_counted(self, o, TPL_STATE_F); }
/* ROM 0xAFBC: phase E init: spawns three sprites, sets the wave count */
static void init_e(Object *self, Object **link, OwnerState *o) {
    (void)link;
    container_spawn_in_list_a(self, TPL_MARK_E1, o); container_spawn_in_list_a(self, TPL_MARK_E2, o); container_spawn_in_list_a(self, TPL_MARK_E3, o);
    o->work_0 = 3; o->events &= ~EV1;
}
/* ROM 0xB048: phase E state: wave motion */
static void state_e(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; wave_state(o, 0x2A, 0); }

/* ---- state F (0xB080): the group is thrown up and to the left ---- */
/* ROM 0xB098: phase F controller: enters phase G on event 1 */
static void ctrl_f(Object *self, Object **link, OwnerState *o) { (void)link; if (o->events & EV1) container_enter_template(self, TPL_STATE_G, o); }
/* ROM 0xB0B4: phase F init: spawns its sprite, starts moving left and down */
static void init_f(Object *self, Object **link, OwnerState *o) {
    (void)link; container_spawn_in_list_a(self, TPL_MARK_F, o);
    o->vel_x = 0; o->vel_y = 2 * FIX_ONE; o->vel_x = (int32_t)0xFFFA0000;
    o->events &= ~EV1;
}
/* ROM 0xB0FA: phase F state: accelerates right while the vertical speed falls off */
static void state_f(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->vel_x += 0x12000; o->vel_y -= 0x2000;
    o->x += o->vel_x; o->y += o->vel_y;
}

/* ---- state G (0xB11C): the last marker flies off to the right and ends the group ---- */
/* ROM 0xB134: phase G controller, does nothing */
static void ctrl_g(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }
/* ROM 0xB136: phase G init: spawns its sprite */
static void init_g(Object *self, Object **link, OwnerState *o) { (void)link; container_spawn_in_list_a(self, TPL_MARK_G, o); }
/* ROM 0xB162: phase G state: accelerates right and ends the group once off the right edge */
static void state_g(Object *self, Object **link, OwnerState *o) {
    (void)self; (void)link;
    o->vel_x += 0xC000;
    o->x += o->vel_x;
    if ((int16_t)(o->x >> 16) > X_LIMIT) gs.group_kill_request = 0xFF;       /* objscript 0x77524 */
}

void objscripts_register_title(void) {
    script_register(ROM_SCRIPT_A_CTRL, ctrl_a); script_register(ROM_SCRIPT_A_INIT, init_a); script_register(ROM_SCRIPT_A_STATE, state_a);
    script_register(ROM_SCRIPT_B_CTRL, ctrl_b); script_register(ROM_SCRIPT_B_INIT, init_b); script_register(ROM_SCRIPT_B_STATE, state_b);
    script_register(ROM_SCRIPT_C_CTRL, ctrl_c); script_register(ROM_SCRIPT_C_INIT, init_c); script_register(ROM_SCRIPT_C_STATE, state_c);
    script_register(ROM_SCRIPT_D_CTRL, ctrl_d); script_register(ROM_SCRIPT_D_INIT, init_d); script_register(ROM_SCRIPT_D_STATE, state_d);
    script_register(ROM_SCRIPT_E_CTRL, ctrl_e); script_register(ROM_SCRIPT_E_INIT, init_e); script_register(ROM_SCRIPT_E_STATE, state_e);
    script_register(ROM_SCRIPT_F_CTRL, ctrl_f); script_register(ROM_SCRIPT_F_INIT, init_f); script_register(ROM_SCRIPT_F_STATE, state_f);
    script_register(ROM_SCRIPT_G_CTRL, ctrl_g); script_register(ROM_SCRIPT_G_INIT, init_g); script_register(ROM_SCRIPT_G_STATE, state_g);
}
