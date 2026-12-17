/* Helpers the controllers of level objects call from their rules (registered under their ROM addresses). */
#include "object/scripts/scripts.h"
#include "object/script.h"
#include "object/types/spawn_group.h"
#include "object/world.h"
#include "player/player.h"
#include "meeko/meeko.h"
#include "text/text.h"
#include "audio_ctl.h"
#include "game.h"

enum {
    TEMPLATE_CODE_BIT = 0x80000000u, TPL_FLYING_HELPER_GROUP = 0x4DB20, HELPER_LANDING_X = 0x134A, HELPER_LANDING_Y = 0x1DD,
    TEXT_FATHER_DIALOGUE = 0x128BE, SEQUENCE_ENTRY_BYTES = 12, PLAYER_EVENT_HELPER = 0x100000, FLYING_HELPER_KIND = 7
};

static void release_meeko_input(Object *self, Object **link, OwnerState *o) {       /* ROM 0x474BA */
    (void)self; (void)link; (void)o; gs.meeko_actor->input_locked = 0;
}

/* ROM 0x48D90: runs the entries of the object's list (owner +0x6E, 12 bytes each: step, two parameter longs): a step with bit 31 set is
 * a routine and the next entry follows at once, any other step is the template to enter. */
static void sequence_next(Object *self, Object **link, OwnerState *o) {
    uint32_t step, a, b;
    o->events &= ~(uint32_t)OWNER_EVENT_BYTE_BIT(0, 1);
    for (;;) {
        uint32_t e = o->spawn_list_b;
        o->spawn_list_b = e + SEQUENCE_ENTRY_BYTES;
        step = rom32(e); a = rom32(e + 4); b = rom32(e + 8);
        o->work_0 = (uint16_t)(a >> 16); o->work_1 = (uint16_t)a;
        o->work_2 = (uint16_t)(b >> 16); o->work_3 = (uint16_t)b;
        if (!(step & TEMPLATE_CODE_BIT)) break;
        script_run(step & 0xFFFFFF, self, link, o);
    }
    container_enter_template(self, step, o);
}

static void check_player_state_12(Object *self, Object **link, OwnerState *o) {     /* ROM 0x494AE */
    (void)self; (void)link;
    if (player.object->state_id != 0x12) return;
    o->events |= OWNER_EVENT_BYTE_BIT(0, 0);
    o->events &= ~(uint32_t)OWNER_EVENT_BYTE_BIT(1, 1);
}
static void lock_player_input(Object *self, Object **link, OwnerState *o) {         /* ROM 0x4A110 */
    (void)self; (void)link; (void)o;
    player.object->input_locked = 1;
    player.object->events &= 0xFFFFF000u;
}
static void clear_direction_by_long_68(Object *self, Object **link, OwnerState *o) {   /* ROM 0x4A180, 0x4A256 */
    (void)self; (void)link;
    if (!o->roll_velocity) return;
    if (o->roll_velocity < 0) o->log_moving_right = 0; else o->log_moving_left = 0;
}
static void count_down_repeats(Object *self, Object **link, OwnerState *o) {        /* ROM 0x4DCCC */
    (void)self; (void)link;
    o->events &= ~(uint32_t)OWNER_EVENT_BYTE_BIT(1, 2);
    o->work_1--;
    if ((int16_t)o->work_1 < 0) o->events |= OWNER_EVENT_BYTE_BIT(1, 5);
}
static void player_touches_flying_helper(Object *self, Object **link, OwnerState *o) {     /* ROM 0x4E098 */
    Object *group;
    player.touched_object = o;
    player.helper_kind = FLYING_HELPER_KIND;
    player.object->events |= PLAYER_EVENT_HELPER;
    group = world_spawn(TPL_FLYING_HELPER_GROUP);                                            /* ROM 0x4DAFC */
    if (group) {
        OwnerState *g = group->data.container.actor;
        g->x = (int32_t)(((uint32_t)g->x & 0xFFFF) | ((uint32_t)HELPER_LANDING_X << 16));
        g->y = (int32_t)(((uint32_t)g->y & 0xFFFF) | ((uint32_t)HELPER_LANDING_Y << 16));
    }
    script_run(0x77524, self, link, o);                                              /* objscript_group_end */
}
static void show_father_dialogue(Object *self, Object **link, OwnerState *o) {        /* ROM 0x619C2 */
    (void)self; (void)link;
    o->events &= ~(uint32_t)OWNER_EVENT_BYTE_BIT(1, 2);
    player.object->state_id = 1;
    text_message_show(TEXT_FATHER_DIALOGUE);
}

void objscripts_register_rule_helpers(void) {
    script_register(0x474BA, release_meeko_input);
    script_register(0x48D90, sequence_next);
    script_register(0x494AE, check_player_state_12);
    script_register(0x4A110, lock_player_input);
    script_register(0x4A180, clear_direction_by_long_68);
    script_register(0x4A256, clear_direction_by_long_68);
    script_register(0x4DCCC, count_down_repeats);
    script_register(0x4E098, player_touches_flying_helper);
    script_register(0x619C2, show_father_dialogue);
}
