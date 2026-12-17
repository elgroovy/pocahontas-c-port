#include "object/actor_group.h"
#include "object/script.h"
#include "game.h"

enum { BOX_X = 0, BOX_Y = 1, BOX_SIZE = 2, BOX_WORDS = 3 };

static OwnerState *heads[ACTOR_GROUPS];

/* ROM 0x75038 clears the table */
void actor_groups_reset(void) { unsigned i; for (i = 0; i < ACTOR_GROUPS; i++) heads[i] = 0; }

/* head of a group's list */
OwnerState *actor_group_first(unsigned group) { return group < ACTOR_GROUPS ? heads[group] : 0; }

/* index of a single group bit */
static int group_of(uint16_t bit) {
    unsigned g;
    if (!bit || (bit & (bit - 1))) return -1;
    for (g = 0; g < ACTOR_GROUPS; g++) if (bit == (1u << g)) return (int)g;
    return -1;
}

/* links an actor into its collision group list */
void actor_group_insert(OwnerState *a) {
    int g = group_of(a->group_bit);
    if (g < 0 || a->in_group) return;
    a->group_link = &heads[g]; a->group_next = heads[g]; heads[g] = a;
    if (a->group_next) a->group_next->group_link = &a->group_next;
    a->in_group = 1;
}

/* unlinks an actor from its collision group list */
void actor_group_remove(OwnerState *a) {
    if (!a->in_group) return;
    *a->group_link = a->group_next;
    if (a->group_next) a->group_next->group_link = a->group_link;
    a->in_group = 0;
}

/* high byte of a box size */
static int8_t box_hi(uint16_t size) { return (int8_t)(size >> 8); }
/* low byte of a box size */
static int8_t box_lo(uint16_t size) { return (int8_t)(size & 0xFF); }

/* ROM 0x7771A. Box lists: hit boxes first, then hurt boxes, in `boxes`. */
int actor_hitbox_collide(OwnerState *other, OwnerState *me) {
    int hit_n, hurt_n, i, j;
    if (other == me || me->hitbox_last < 0 || other->hurtbox_last < 0) return 0;
    if (!me->hit_response) return 0;
    hit_n = me->hitbox_last + 1; hurt_n = other->hurtbox_last + 1;
    for (i = 0; i < hit_n; i++) {
        const uint16_t *b = &me->boxes[i * BOX_WORDS];
        for (j = 0; j < hurt_n; j++) {
            const uint16_t *a = &other->boxes[(other->hitbox_last + 1 + j) * BOX_WORDS];
            int dx = (int16_t)(a[BOX_X] - b[BOX_X]), dy = (int16_t)(a[BOX_Y] - b[BOX_Y]);
            if (dx >= box_hi(b[BOX_SIZE]) || dx < box_hi(a[BOX_SIZE])) continue;       /* a's size word is negated: extent to the left */
            if (dy >= box_lo(b[BOX_SIZE]) || dy < box_lo(a[BOX_SIZE])) continue;
            if (!(other->hit_event & 0x80)) other->events |= 1u << (other->hit_event & 31);
            hit_response_run(me->hit_response, me, other);
            return 1;
        }
    }
    return 0;
}

/* ROM 0x77590: `me` must have a hit response; walk the target groups from bit 15 down. The next pointer is read before the test because
 * the response may remove the other actor from its list. */
void actor_groups_collide(OwnerState *me) {
    int g;
    if (!me->hit_response) return;
    for (g = ACTOR_GROUPS - 1; g >= 0; g--) {
        OwnerState *o, *next;
        if (!(me->target_groups & (1u << g))) continue;
        for (o = heads[g]; o; o = next) { next = o->group_next; actor_hitbox_collide(o, me); }
    }
}
