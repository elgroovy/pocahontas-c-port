/* Velocity helpers shared by the actor scripts. */
#ifndef OWNER_MOTION_H
#define OWNER_MOTION_H
#include "object/owner_state.h"

enum { OWNER_HFLIP = 0x800 };

/* ROM 0x7162E math_approach_value_long: moves *field toward target by at most step. A mirrored actor (base_attr horizontal flip) has the
 * target negated, except for the vertical velocity (mirror = 0), so scripts can be written for an actor that faces right. */
static inline void owner_approach(const OwnerState *o, int32_t *field, int32_t target, int32_t step, int mirror) {
    int32_t v = *field;
    if (mirror && (o->base_attr & OWNER_HFLIP)) target = -target;
    if (v == target) return;
    if (v > target) { v -= step; *field = v > target ? v : target; }
    else { v += step; *field = v < target ? v : target; }
}
#endif
