#include "object/types/pad_input_source.h"
#include "input/pad.h"
#include "game.h"

enum { BASE_ATTR_HFLIP = 0x800, DERIVED_MASK = 0x7000, CONTROL_MASK = 0xFFF };

/* ROM 0x790B4 */
static int pad_source_update(Object *self, Object **link, OwnerState *owner) {
    uint32_t control; (void)self; (void)link;
    if (owner->character_id == gs.player_character_id) {
        const Pad *p = &pad[0];
        uint16_t word;
        if (!owner->input_locked) owner->events &= ~(uint32_t)CONTROL_MASK;
        word = (uint16_t)((p->current & 0xFF00) | (p->pressed & 0x00FF));
        if (owner->input_locked) word &= (uint16_t)~CONTROL_MASK;
        owner->events |= word;
    }
    owner->events &= ~(uint32_t)DERIVED_MASK;
    if (owner->vel_x == 0) owner->events |= OWNER_INPUT_IDLE;      /* ROM tests the whole long at +0x2A */
    control = owner->events;
    if (owner->base_attr & BASE_ATTR_HFLIP) {
        if (control & PAD_RIGHT) owner->events |= OWNER_INPUT_BACK;
        if (control & PAD_LEFT)  owner->events |= OWNER_INPUT_FORWARD;
    } else {
        if (control & PAD_RIGHT) owner->events |= OWNER_INPUT_FORWARD;
        if (control & PAD_LEFT)  owner->events |= OWNER_INPUT_BACK;
    }
    return OBJECT_NEXT;
}

/* ROM 0x79166 */
static void pad_source_init(Object *self, uint32_t tpl, OwnerState *owner) { (void)owner; gs.pad_source_flag = 0; object_init_header(self, tpl); }

const ObjectType objtype_pad_input_source = { pad_source_update, object_destroy_default, object_suspend_default, object_resume_default, pad_source_init };
