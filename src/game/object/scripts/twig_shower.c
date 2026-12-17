/* Level 1 twig shower (ROM 0x47968..0x47DAE): a task that drops bundles of twigs from three trees while the camera is between x 0x161B and
 * 0x192C. A bundle (group 0x47A82) shows its figure, breaks away as a platform that two hits knock down, and falls until it leaves the screen.
 * Nothing in the ROM calls the routine that starts the task (0x47968, in the data of template 0x47954), so the shower never happens in the
 * original; it is ported because the code is part of the level. */
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "collision/surface.h"
#include "core/frame_task.h"
#include "core/random.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    TPL_BUNDLE_GROUP = 0x47A82, TPL_BUNDLE_HANGING = 0x47AEA, TPL_BUNDLE_PLATFORM = 0x47B4A, TPL_BUNDLE_BREAKING = 0x47C5E,
    TPL_BUNDLE_FALLING = 0x47CDE, TPL_FIGURE_HANGING = 0x47B36, TPL_PLATFORM = 0x47BC6, TPL_FIGURE_PLATFORM = 0x47C4A,
    TPL_FIGURE_BREAKING = 0x47CA8, TPL_FIGURE_FALLING = 0x47D6A, TPL_EXTRA_GROUP = 0x4D47E, ROM_TREE_X = 0x47998, SCRIPT_GROUP_END = 0x77524,
    EV_OFF_SCREEN = EV(0, 0), EV_STRUCK = EV(0, 1), EV_STRUCK_AGAIN = EV(0, 2), EV_FALL = EV(0, 3), EV_HANG_DONE = EV(1, 2), EV_BREAK = EV(1, 3),
    TREES = 3, TASK_PRIORITY = 0x1000, FIRST_DELAY = 0x78, FIRST_EXTRA_DELAY = 10, EXTRA_DELAY = 300, DELAY_MIN = 300, DELAY_SPREAD = 300,
    NEIGHBOUR_DELAY = 10, BUNDLE_Y = 0x21B, EXTRA_X = 0x180B, EXTRA_Y = 0x2B1, AREA_X0 = 0x161B, AREA_X1 = 0x192C, AREA_Y0 = 0xAE, AREA_Y1 = 0x2BC,
    PLATFORM_DELAY = 0xB4, STRUCK_DELAY = 0x78, FALL_ACCEL = 0x3333, FALL_SPEED = 0x40000, BUNDLE_CHARACTER = 0x20, SCREEN_W = 0x140, SCREEN_H = 0xF0
};

typedef struct ShowerTask { FrameTask t; int16_t tree[TREES]; int16_t extra; } ShowerTask;   /* C only: the task's 8 bytes of data */

/* C only: replaces the pixel part of a 16.16 position */
static void set_pixel(int32_t *v, int16_t px) { *v = (int32_t)(((uint32_t)(uint16_t)px << 16) | ((uint32_t)*v & 0xFFFF)); }
/* C only: the state switch of the controllers (clr.w $5A, then 0x786EE) */
static void change(Object *self, OwnerState *o, uint32_t tpl) { o->initial_frame = 0; container_enter_template(self, tpl, o); }

/* C only: the world_spawn + place sequence shared by ROM 0x47A4C and 0x4D432 */
static OwnerState *spawn_group_at(uint32_t tpl, int16_t x, int16_t y) {
    Object *g = world_spawn(tpl);
    OwnerState *a;
    if (!g) return 0;
    a = g->data.container.actor;
    set_pixel(&a->x, x); set_pixel(&a->y, y);
    return a;
}

/* ROM 0x4799E: one countdown per tree. A bundle that was knocked down negates its tree's countdown, which then wakes a neighbouring tree. */
static void shower_run(FrameTask *t) {
    ShowerTask *s = (ShowerTask *)t;
    int i;
    if (gs.camera_x < AREA_X0 || gs.camera_x > AREA_X1 || gs.camera_y < AREA_Y0 || gs.camera_y > AREA_Y1) return;
    for (i = 0; i < TREES; i++) {
        int16_t left = --s->tree[i];
        if (left == 0) {                                                                             /* ROM 0x47A02 */
            OwnerState *a;
            s->tree[i] = (int16_t)(random_below(DELAY_SPREAD) + DELAY_MIN);
            a = spawn_group_at(TPL_BUNDLE_GROUP, (int16_t)rom16(ROM_TREE_X + 2u * (unsigned)i), BUNDLE_Y);   /* ROM 0x47A4C */
            if (a) a->shower_countdown = &s->tree[i];
        } else if (left < 0) {
            int j = (int)random_below(2) * 2 - 1 + i;
            if (j == -1) j = 1;
            if (j == TREES) j = 1;
            s->tree[j] = NEIGHBOUR_DELAY;
            s->tree[i] = (int16_t)-s->tree[i];
        }
    }
    if (--s->extra == 0) {
        s->extra = EXTRA_DELAY;
        spawn_group_at(TPL_EXTRA_GROUP, EXTRA_X, EXTRA_Y);                                           /* ROM 0x4D432 */
    }
}

/* ROM 0x47968: starts the task (no caller in the ROM) */
void twig_shower_start(void) {
    ShowerTask *s = (ShowerTask *)frame_task_register(sizeof *s, TASK_PRIORITY, shower_run);
    int i;
    for (i = 0; i < TREES; i++) s->tree[i] = FIRST_DELAY;
    s->extra = FIRST_EXTRA_DELAY;
}

static void bundle_start_ctrl(Object *self, Object **link, OwnerState *o) {     /* ROM 0x47AC2: always moves on */
    (void)link; change(self, o, TPL_BUNDLE_HANGING);
}
static void bundle_start_init(Object *self, Object **link, OwnerState *o) {     /* ROM 0x47ADC */
    (void)self; (void)link;
    o->character_id = BUNDLE_CHARACTER;
    o->cull_flags = OWNER_CULL_NEVER;
}
static void hanging_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47B02 */
    (void)link; if (o->events & EV_HANG_DONE) change(self, o, TPL_BUNDLE_PLATFORM);
}
static void hanging_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47B1E */
    (void)link; container_spawn_in_list_a(self, TPL_FIGURE_HANGING, o);
}
static void platform_ctrl(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47B62 */
    (void)link;
    if (o->events & EV_FALL) { change(self, o, TPL_BUNDLE_FALLING); return; }
    if ((o->events & (EV_STRUCK | EV_STRUCK_AGAIN)) == (EV_STRUCK | EV_STRUCK_AGAIN)) {              /* ROM 0x47B8C */
        o->events &= ~(uint32_t)(EV_STRUCK | EV_STRUCK_AGAIN);
        o->work_0 = (uint16_t)(o->work_0 + STRUCK_DELAY);
        if (o->shower_countdown) *o->shower_countdown = (int16_t)-*o->shower_countdown;
    }
}
static void platform_init(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47BA4 */
    (void)link;
    container_spawn_in_list_a(self, TPL_PLATFORM, o);
    o->work_0 = PLATFORM_DELAY;
}
static void waiting_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47BF6 */
    (void)link; if (o->events & EV_BREAK) change(self, o, TPL_BUNDLE_BREAKING);
}
static void waiting_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47C12: holds the figure on its first frame */
    Object *f;
    (void)link;
    o->events &= ~(uint32_t)EV_BREAK;
    f = container_spawn_in_list_a(self, TPL_FIGURE_PLATFORM, o);
    if (f) { f->data.sprite_actor.timer = 0; f->data.sprite_actor.frame_request = 0; }
}
static void waiting_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47C38 */
    (void)self; (void)link;
    if (--o->work_0 == 0) o->events |= EV_BREAK;
}
static void breaking_ctrl(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47C76: rts */
    (void)self; (void)link; (void)o;
}
static void breaking_init(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47C78 */
    (void)link;
    o->events &= ~(uint32_t)EV_HANG_DONE;
    container_spawn_in_list_a(self, TPL_FIGURE_BREAKING, o);
}
static void breaking_state(Object *self, Object **link, OwnerState *o) {        /* ROM 0x47C96 */
    (void)self; (void)link;
    o->x += o->vel_x; o->y += o->vel_y;
}
/* ROM 0x47CBC: an actor runs into the platform: it is stopped and the bundle counts a hit */
static void platform_contact(Surface *surface, OwnerState *actor) {
    surface->owner->events |= EV_STRUCK;
    actor->vel_x = 0;
}
static void falling_ctrl(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47CF6 */
    if (o->events & EV_OFF_SCREEN) script_run(SCRIPT_GROUP_END, self, link, o);
}
static void falling_init(Object *self, Object **link, OwnerState *o) {          /* ROM 0x47D04: the figure on its last frame */
    Object *f;
    (void)link;
    o->layer = (uint16_t)(o->layer + 1);
    f = container_spawn_in_list_a(self, TPL_FIGURE_FALLING, o);
    if (f) { f->data.sprite_actor.timer = 0; f->data.sprite_actor.frame_request = (uint16_t)(rom16(f->data.sprite_actor.anim) - 1); }
}
static void falling_state(Object *self, Object **link, OwnerState *o) {         /* ROM 0x47D3A */
    int16_t x, y;
    (void)self; (void)link;
    o->vel_y += FALL_ACCEL;
    if (o->vel_y - FALL_SPEED >= 0) o->vel_y = FALL_SPEED;
    y = (int16_t)((o->y >> 16) - gs.camera_y);                                                       /* ROM 0x47D7E */
    x = (int16_t)((o->x >> 16) + o->anchor->x - gs.camera_x);
    if (y < 0 || y >= SCREEN_H || x < 0 || x >= SCREEN_W) o->events |= EV_OFF_SCREEN;
    o->x += o->vel_x; o->y += o->vel_y;
}

void objscripts_register_twig_shower(void) {
    surface_callback_register(0x47CBC, platform_contact);
    script_register(0x47AC2, bundle_start_ctrl);  script_register(0x47ADC, bundle_start_init);
    script_register(0x47B02, hanging_ctrl);       script_register(0x47B1E, hanging_init);
    script_register(0x47B62, platform_ctrl);      script_register(0x47BA4, platform_init);
    script_register(0x47BF6, waiting_ctrl);       script_register(0x47C12, waiting_init);    script_register(0x47C38, waiting_state);
    script_register(0x47C76, breaking_ctrl);      script_register(0x47C78, breaking_init);   script_register(0x47C96, breaking_state);
    script_register(0x47CF6, falling_ctrl);       script_register(0x47D04, falling_init);    script_register(0x47D3A, falling_state);
}
