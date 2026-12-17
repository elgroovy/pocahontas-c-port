/* Level 1 zone watcher (spawn group 0x445EC, child 0x44614, end template 0x44742): a rectangle of the level (the first four words of the ROM list kept in
 * the actor block, `spawn_list_a`). While Pocahontas (or Meeko) stands on the ground inside it the watcher raises events that the generated
 * controller turns into the end template; the end template lets the characters sink 2 pixels, starts the time limit message of level 1 and plays
 * the effect sprite. Names: zone_watch_*. */
#include "player/player.h"
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "object/types/spawn_group.h"
#include "core/frame_task.h"
#include "text/text.h"
#include "meeko/meeko.h"
#include "level/level_hints.h"
#include "game.h"

#define EV(byte, bit) OWNER_EVENT_BYTE_BIT(byte, bit)

enum {
    EV_PLAYER_INSIDE = EV(0, 0), EV_MEEKO_INSIDE = EV(0, 1), EV_PLAYER_OR_MEEKO_ACTIVE = EV(0, 2),
    EV_ON_GROUND = 0x8000, STATE_PLAYER_ACTIVE_EXCLUDED = 4,
    FRAME_TASK_PRIORITY = 0x6000, MESSAGE_DELAY = 0x32, SWITCH_HINT_FRAMES = 0xE10, ROM_LEVEL1_TIME_MESSAGE = 0x11856, ROM_ZONE_TASK = 0x4481C
};

/* ROM 0x4465C (init of 0x44614): the sprite of the group starts at frame 1 */
static void zone_watch_init_tail(Object *self, Object **link, OwnerState *o) {
    Object *s = container_last_spawned();
    (void)self; (void)link; (void)o;
    s->data.sprite_actor.timer = 0;
    s->data.sprite_actor.frame_request = 1;
}

/* the world position of an actor (position words plus the anchor) lies inside the rectangle at `r` */
/* ROM 0x4E570: test: is the actor inside a region entry */
static int inside(const OwnerState *a, uint32_t r) {
    int16_t x = (int16_t)((int16_t)(a->x >> 16) + a->anchor->x), y = (int16_t)((int16_t)(a->y >> 16) + a->anchor->y);
    return !(x < (int16_t)rom16(r) || x > (int16_t)rom16(r + 4) || y < (int16_t)rom16(r + 2) || y > (int16_t)rom16(r + 6));
}

/* ROM 0x44668 (state of 0x44614) */
static void zone_watch_state_tail(Object *self, Object **link, OwnerState *o) {
    OwnerState *p = player.object, *m = gs.meeko_actor;
    (void)self; (void)link;
    o->events &= 0xF8FFFFFFu;
    if ((p->events & EV_ON_GROUND) && inside(p, o->spawn_list_a)) {
        o->events |= EV_PLAYER_INSIDE;
        if (p->state_id != STATE_PLAYER_ACTIVE_EXCLUDED) o->events |= EV_PLAYER_OR_MEEKO_ACTIVE;
    }
    if ((m->events & EV_ON_GROUND) && inside(m, o->spawn_list_a)) {
        o->events |= EV_MEEKO_INSIDE;
        if (m->state_id == 0x15 || m->state_id == 0x19 || m->state_id == 0xE) o->events |= EV_PLAYER_OR_MEEKO_ACTIVE;
    }
}

/* ROM 0x4481C: after the delay the time limit message of level 1 is shown */
static void zone_watch_message_task(FrameTask *t) {
    if (t->timer) return;
    frame_task_unregister(t);
    if (gs.level_number == 1) text_message_show(ROM_LEVEL1_TIME_MESSAGE);
}

/* ROM 0x447A8 (init of 0x44742) */
static void zone_watch_end_init_tail(Object *self, Object **link, OwnerState *o) {
    FrameTask *t;
    (void)self; (void)link;
    if (o->events & EV_MEEKO_INSIDE) { gs.meeko_actor->events &= ~(uint32_t)EV_ON_GROUND; gs.meeko_actor->y += 0x20000; }
    if (o->events & EV_PLAYER_INSIDE) { player.object->events &= ~(uint32_t)EV_ON_GROUND; player.object->y += 0x20000; }
    if (meeko.first_hint_armed) return;
    meeko.first_hint_armed = 0xFF;
    gs.hints[HINT_SWITCH_CHARACTER].frames = SWITCH_HINT_FRAMES;
    t = frame_task_register(sizeof *t, FRAME_TASK_PRIORITY, zone_watch_message_task);
    t->timer = MESSAGE_DELAY;
}

void objscripts_register_zone_watch(void) {
    script_register(0x4465C, zone_watch_init_tail);
    script_register(0x44668, zone_watch_state_tail);
    script_register(0x447A8, zone_watch_end_init_tail);
}
