/* Ported object scripts, registered under the ROM address of the 68000 code they replace (object/script.h). */
#ifndef OBJECT_SCRIPTS_H
#define OBJECT_SCRIPTS_H
#include <stdint.h>
#include "object/object.h"
#include "object/owner_state.h"
void objscripts_register_all(void);
void objscripts_register_title(void);     /* title screen letters, ROM 0xAC80..0xB170 */
void objscripts_register_menu(void);      /* main menu cursor, ROM 0xA148..0xA2CC */
void objscripts_register_water_props(void);
void objscripts_register_zone_watch(void);
void objscripts_register_swarm(void);
void objscripts_register_log_barrier(void);
void swarm_spawn(void);                       /* ROM 0x47148 */     /* level 1 lily pads and splashes, ROM 0x45680..0x45B40 */
void objscripts_register_falling_props(void);   /* level 1 falling leaf platforms, ROM 0x46826..0x46CFE */
void objscripts_register_rule_helpers(void);
void objscripts_register_deer(void);           /* level 1 deer, ROM 0x48CE6..0x49394 */
void objscripts_register_boulder(void);        /* level 1 boulder, ROM 0x49DF6..0x4A27A */
void objscripts_register_bush(void);
void objscripts_register_meeko_swim(void);      /* Meeko in the water, ROM 0x58DEC..0x5911E */
void objscripts_register_twig_shower(void);     /* twig debris, ROM 0x47968..0x47DAE */
void twig_shower_start(void);                   /* ROM 0x47968: no caller in the ROM */
void beehive_spawn(int16_t x, int16_t y, int16_t spot_x, int16_t spot_y, OwnerState *target);   /* ROM 0x45B28 */
void objscripts_register_beehive(void);     /* beehive and its bees, ROM 0x45B28..0x464E6 */
void objscripts_register_meeko_carry(void);     /* Meeko's walk-in and carry sequences, ROM 0x5A46E..0x5B1EA */
void bush_pot_spawn(int16_t x, int16_t y, uint16_t attr);   /* ROM 0x496C8 (unreached) */
void bush_drop_spawn(int16_t x, int16_t y);                  /* ROM 0x49676 (only a later level's scene calls it) */
void objscripts_register_otter(void);          /* level 1 otters, ROM 0x50372..0x50FE0 */
void objscripts_register_level1_events(void); /* level 1 ability spots and end scene, ROM 0x564FA..0x61F4A */
void objscripts_register_wind_guide(void);     /* level 1 wind guide, ROM 0x55404..0x56398 */
void wind_guide_waypoints_start(uint32_t list); /* ROM 0x55F82 */
void objscripts_register_password(void);       /* the password entry screen, ROM 0x13B16..0x13DE4 */
void objscripts_register_game_over(void);      /* the game over screen's spirit, ROM 0x3090E..0x30974 */
void objscripts_register_full_health(void);    /* the effect at full health, ROM 0x71B4A..0x71C78 */
void objscripts_register_stone_slab(void);     /* ROM 0x565D6..0x568A2 (unreached) */
void stone_slab_spawn(void);                   /* ROM 0x565D6 (unreached) */
void objscripts_register_glide_leaves(void);   /* the glide's leaves, ROM 0x44180..0x44494 */
void objscripts_register_death_scene(void);    /* the death scene, ROM 0x428B0..0x429DA */
void objscripts_register_checkpoint(void);     /* checkpoint signs and level entrances */
void objscripts_register_flying_helper(void); /* level 1 flying animal helper, ROM 0x4DB7C..0x4E15E */           /* level 1 rustling bush, ROM 0x493E2..0x49672 */
void effect_splash_spawn(int16_t x, int16_t y);  /* ROM 0x70AA4 */
/* the floating log's direction bookkeeping, also used by the object the bushes drop */
void floating_log_set_direction_flags(OwnerState *o);    /* ROM 0x45506 */
void floating_log_clear_direction_flag(OwnerState *o);   /* ROM 0x45522 */
void floating_log_surface_hold(OwnerState *target, OwnerState *actor, uint32_t mask);   /* ROM 0x4562A, also used by the lily pads */
void objscripts_register_floating_log(void);   /* level 1 floating logs, ROM 0x44D30..0x45540 */
int32_t owner_world_x_long(const OwnerState *a);   /* high word + anchor, fraction kept (swap/add.w/swap in the ROM) */
void floating_log_contact_range(const OwnerState *log, int32_t *log_x, int32_t *lo, int32_t *hi);   /* ROM table 0x37EC0 */
void floating_log_reset(void);                 /* ROM 0x44D30 */
Object *floating_log_spawn_in(Object **list, int16_t x, int16_t y, uint16_t flags, int16_t left, int16_t right, int16_t saved_left, int16_t saved_right);   /* ROM 0x44DC6 */
void floating_log_spawn(int16_t x, int16_t y, uint16_t flags, int16_t left, int16_t right, int16_t saved_left, int16_t saved_right);   /* ROM 0x44D36 */
void objscripts_register_story(void);     /* story screen eyes, ROM 0xA430..0xA4B4 */
#endif
