#include "object/scripts/scripts.h"
#include "object/script.h"
#include "player/player.h"
#include "object/types/spawn_group.h"
#include "game.h"

/* ROM 0x77524 (objscript_group_end): asks the running spawn group to destroy itself after its pass (st -0x56CC) */
static void objscript_group_end(Object *self, Object **link, OwnerState *o) { (void)self; (void)link; (void)o; gs.group_kill_request = 0xFF; }

void objscripts_register_all(void) {
    script_set_template_spawner(container_spawn_template);
    script_register(0x77524, objscript_group_end);
    objscripts_register_title(); objscripts_register_menu(); objscripts_register_story(); objscripts_register_player(); objscripts_register_floating_log(); objscripts_register_water_props(); objscripts_register_falling_props(); objscripts_register_zone_watch(); objscripts_register_swarm(); objscripts_register_log_barrier(); objscripts_register_twig_shower(); objscripts_register_beehive(); objscripts_register_rule_helpers();
    objscripts_register_deer(); objscripts_register_bush(); objscripts_register_boulder(); objscripts_register_otter(); objscripts_register_level1_events(); objscripts_register_flying_helper(); objscripts_register_wind_guide(); objscripts_register_death_scene(); objscripts_register_glide_leaves(); objscripts_register_stone_slab(); objscripts_register_full_health(); objscripts_register_game_over(); objscripts_register_password(); objscripts_register_checkpoint();
}
