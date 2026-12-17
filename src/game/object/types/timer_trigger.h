/* Object types 5 objtype_timer_trigger (ROM 0x78602 update, 0x78634 init) and 12 objtype_random_timer_trigger (0x78666 update, 0x78696 init).
 * Timer templates: +0xC period (long), +0x10 repeat flag, +0x11 owner event bit. Random timer templates: +0xC min, +0xE max (words),
 * +0x10 repeat flag, +0x11 event bit. When the countdown runs out the owner event bit is raised; without repeat the object destroys itself. */
#ifndef TIMER_TRIGGER_H
#define TIMER_TRIGGER_H
#include "object/object.h"

extern const ObjectType objtype_timer_trigger;
extern const ObjectType objtype_random_timer_trigger;
#endif
