/* Pocahontas's death: the level's watch task and the death scene (ROM 0x42710..0x42A34). */
#ifndef DEATH_SCENE_H
#define DEATH_SCENE_H
void death_watch_start(void);      /* ROM 0x42710 */
void state_death_scene(void);      /* ROM 0x427F0 */
#endif
