/* Level 1 log barrier (spawn group 0x478B2, child 0x4791E whose init 0x4794E does nothing): an invisible wall that rolling logs cannot pass.
 * Actor definition 0x478CA: group 14, targets the logs (group bit 8), hit response 0x478DA. Names: log_barrier_*. */
#include "object/script.h"
#include "object/scripts/scripts.h"
#include "game.h"

enum { EV_LOG_BLOCKED = 0x10000 };

/* ROM 0x478DA: the log `other` touches the barrier at gs.actor_origin_x: a log moving towards the barrier is pushed back by its own travel (twice)
 * and stopped and gets the event bit 16; a log moving away is released. */
static void log_barrier_hit_response(OwnerState *self, OwnerState *other) {
    int16_t d = (int16_t)((int16_t)(other->x >> 16) + other->anchor->x - gs.actor_origin_x);
    int towards;
    (void)self;
    towards = d >= 0 ? other->vel_x < 0 : other->vel_x > 0;
    if (!towards) { other->events &= ~(uint32_t)EV_LOG_BLOCKED; return; }
    other->events |= EV_LOG_BLOCKED;
    other->x -= other->vel_x; other->x -= other->vel_x;
    other->vel_x = 0;
}

/* ROM 0x4794E (init of 0x4791E): nothing to do */
static void log_barrier_init_tail(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; }

void objscripts_register_log_barrier(void) {
    hit_response_register(0x478DA, log_barrier_hit_response);
    script_register(0x4794E, log_barrier_init_tail);
}
