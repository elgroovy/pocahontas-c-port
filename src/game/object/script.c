#include "object/script.h"
#include <stdio.h>
#include "game.h"

enum { SCRIPTS_MAX = 2048, MISSING_MAX = 256, TEMPLATE_JMP = 0x4EF9, ROM_SPAWN_TEMPLATE_CHILD = 0x7876E };

typedef struct Entry { uint32_t addr; ScriptFn fn; } Entry;
typedef struct HitEntry { uint32_t addr; HitResponseFn fn; } HitEntry;
static Entry    scripts[SCRIPTS_MAX];
static unsigned n_scripts;
static uint32_t missing[MISSING_MAX];
static unsigned n_missing;

static HitEntry hits[SCRIPTS_MAX];
static unsigned n_hits;

static TemplateSpawnFn template_spawner;
/* C only: connects the script runner to the template spawner */
void script_set_template_spawner(TemplateSpawnFn fn) { template_spawner = fn; }

/* C only: empties the table of ported routines */
void script_registry_clear(void) { n_scripts = 0; n_hits = 0; n_missing = 0; }

/* C only: registers the C port of the routine at a ROM address */
void script_register(uint32_t rom_addr, ScriptFn fn) {
    unsigned i;
    for (i = 0; i < n_scripts; i++) if (scripts[i].addr == rom_addr) { scripts[i].fn = fn; return; }
    if (n_scripts >= SCRIPTS_MAX) return;
    scripts[n_scripts].addr = rom_addr; scripts[n_scripts].fn = fn; n_scripts++;
}

/* C only: diagnostic: remembers a ROM routine with no port */
static void report_missing(uint32_t rom_addr) {
    unsigned i;
    for (i = 0; i < n_missing; i++) if (missing[i] == rom_addr) return;
    if (n_missing < MISSING_MAX) missing[n_missing++] = rom_addr;
    fprintf(stderr, "script 0x%06X is not ported yet\n", (unsigned)rom_addr);
}

/* C only: runs the port of the routine at a ROM address (the original jumps to it) */
void script_run(uint32_t rom_addr, Object *self, Object **link, OwnerState *owner) {
    unsigned i;
    if (!rom_addr) return;
    rom_addr &= 0xFFFFFF;
    for (i = 0; i < n_scripts; i++) if (scripts[i].addr == rom_addr) { scripts[i].fn(self, link, owner); return; }
    /* A script address that is a template header (jmp object_spawn_template_child, ROM 0x7876E): running it spawns that template as the child
     * of the container once (the call clears the container's script), the way the original executes the jmp with a2 = the address. */
    if (self && template_spawner && rom16(rom_addr) == TEMPLATE_JMP && (rom32(rom_addr + 2) & 0xFFFFFF) == ROM_SPAWN_TEMPLATE_CHILD) { if (template_spawner) template_spawner(self, rom_addr, owner); return; }
    report_missing(rom_addr);
}

/* C only: registers the C port of a hit response routine */
void hit_response_register(uint32_t rom_addr, HitResponseFn fn) {
    unsigned i;
    for (i = 0; i < n_hits; i++) if (hits[i].addr == rom_addr) { hits[i].fn = fn; return; }
    if (n_hits < SCRIPTS_MAX) { hits[n_hits].addr = rom_addr; hits[n_hits].fn = fn; n_hits++; }
}

/* C only: runs the port of a hit response routine (template +0x3A) */
void hit_response_run(uint32_t rom_addr, OwnerState *self, OwnerState *other) {
    unsigned i;
    if (!rom_addr) return;
    rom_addr &= 0xFFFFFF;
    for (i = 0; i < n_hits; i++) if (hits[i].addr == rom_addr) { hits[i].fn(self, other); return; }
    report_missing(rom_addr);
}

/* C only: diagnostic counter */
unsigned script_missing_count(void) { return n_missing; }
