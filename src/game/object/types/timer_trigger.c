#include "object/types/timer_trigger.h"
#include "core/random.h"
#include "game.h"

/* bset of the owner event */
static void raise_event(OwnerState *owner, uint8_t event_bit) {
    if (!(event_bit & 0x80)) owner->events |= 1u << (event_bit & 31);      /* bset d0,d1 on a data register: bit number mod 32 */
}

/* ROM 0x78602 */
static int timer_update(Object *self, Object **link, OwnerState *owner) {
    TimerTriggerData *t = &self->data.timer_trigger;
    if (--t->timer < 0) {
        raise_event(owner, t->event_bit);
        if (!t->repeat) return object_destroy_default(self, link, owner);
        t->timer = (int32_t)t->period;
    }
    return OBJECT_NEXT;
}
/* ROM 0x78634 */
static void timer_init(Object *self, uint32_t tpl, OwnerState *owner) {
    TimerTriggerData *t = &self->data.timer_trigger; (void)owner;
    object_init_header(self, tpl);
    t->period = rom32(tpl + 0xC); t->timer = (int32_t)t->period; t->event_bit = rom8(tpl + 0x11); t->repeat = rom8(tpl + 0x10);
}

/* ROM 0x786C4 random_range_to_field: timer = min + random(max - min) */
static void random_reload(RandomTimerData *t) {
    t->timer = (int16_t)(t->min_frames + random_below((uint16_t)(t->max_frames - t->min_frames)));
}
/* ROM 0x78666 */
static int random_update(Object *self, Object **link, OwnerState *owner) {
    RandomTimerData *t = &self->data.random_timer;
    if (--t->timer < 0) {
        raise_event(owner, t->event_bit);
        if (!t->repeat) return object_destroy_default(self, link, owner);
        random_reload(t);
    }
    return OBJECT_NEXT;
}
/* ROM 0x78696 */
static void random_init(Object *self, uint32_t tpl, OwnerState *owner) {
    RandomTimerData *t = &self->data.random_timer; (void)owner;
    object_init_header(self, tpl);
    t->min_frames = (int16_t)rom16(tpl + 0xC); t->max_frames = (int16_t)rom16(tpl + 0xE);
    t->event_bit = rom8(tpl + 0x11); t->repeat = rom8(tpl + 0x10);
    random_reload(t);
}

const ObjectType objtype_timer_trigger = { timer_update, object_destroy_default, object_suspend_default, object_resume_default, timer_init };
const ObjectType objtype_random_timer_trigger = { random_update, object_destroy_default, object_suspend_default, object_resume_default, random_init };
