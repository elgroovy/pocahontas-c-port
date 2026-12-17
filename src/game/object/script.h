/* Script registry. The original templates embed 68000 code: per-frame scripts at template +0xC / +0x10, inline controller code at +0x18,
 * actor hit-response code. Ported scripts are C functions registered under the ROM address of the code they replace, so templates keep
 * their original data. A script that is not ported is reported once and skipped (see script_missing_count). */
#ifndef SCRIPT_H
#define SCRIPT_H
#include <stdint.h>
#include "object/object.h"

/* self = the object running the script (a0), link = the slot pointing at it (a4), owner = the actor state (a1). */
typedef void (*ScriptFn)(Object *self, Object **link, OwnerState *owner);
/* Hit response of an actor (OwnerState.hit_response): self = the actor that was hit, other = the actor whose hurt box touched it. */
typedef void (*HitResponseFn)(OwnerState *self, OwnerState *other);

void     script_register(uint32_t rom_addr, ScriptFn fn);
void     script_registry_clear(void);
/* Runs the script at rom_addr; address 0 means "none". Unported scripts are logged once and counted. */
void     script_run(uint32_t rom_addr, Object *self, Object **link, OwnerState *owner);
/* A script address that is a template header (jmp 0x7876E) spawns that template as the container's child: the function that does it is set by the object system. */
typedef void (*TemplateSpawnFn)(Object *container, uint32_t template_rom, OwnerState *owner);
void     script_set_template_spawner(TemplateSpawnFn fn);
void     hit_response_register(uint32_t rom_addr, HitResponseFn fn);
void     hit_response_run(uint32_t rom_addr, OwnerState *self, OwnerState *other);
unsigned script_missing_count(void);
#endif
