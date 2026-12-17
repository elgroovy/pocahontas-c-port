/* Tests of the object system core with synthetic templates in a fake ROM. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "object/object.h"

const uint8_t *g_rom; size_t g_rom_len;
void hw_vdp_ctrl(uint16_t w) { (void)w; } void hw_vdp_data(uint16_t w) { (void)w; }
uint8_t hw_read_pad(int p) { (void)p; return 0xFF; } void hw_audio_start(void) {} void hw_audio_send(const uint8_t *b, int n) { (void)b; (void)n; } uint8_t hw_audio_var(uint8_t i) { (void)i; return 0; }
void hw_fatal(const char *m) { printf("fatal: %s\n", m); exit(2); } void hw_frame_done(void) {}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t rom[0x200];
/* template layout: +6 type offset (index*20), +8 link to the next template */
static void put_template(uint32_t at, unsigned type, uint32_t next) {
    rom[at + 6] = 0; rom[at + 7] = (uint8_t)(type * 20);
    rom[at + 8] = (uint8_t)(next >> 24); rom[at + 9] = (uint8_t)(next >> 16); rom[at + 10] = (uint8_t)(next >> 8); rom[at + 11] = (uint8_t)next;
}
static int log_run[16], n_run;
static int t_update(Object *s, Object **link, OwnerState *o) { (void)link; (void)o; log_run[n_run++] = s->data.raw[0]; return OBJECT_NEXT; }
static void t_init(Object *s, uint32_t tpl, OwnerState *o) { (void)o; object_init_header(s, tpl); s->data.raw[0] = rom[tpl + 12]; }
static int t_destroy(Object *s, Object **link, OwnerState *o) { return object_destroy_default(s, link, o); }
static int t_suspend(Object *s, Object **link, OwnerState *o) { return object_suspend_default(s, link, o); }
static int t_resume(Object *s, Object **link, OwnerState *o) { return object_resume_default(s, link, o); }

int main(void) {
    static const ObjectType type = { t_update, t_destroy, t_suspend, t_resume, t_init };
    OwnerState owner; Object *head = 0; unsigned k;
    memset(&owner, 0, sizeof owner); g_rom = rom; g_rom_len = sizeof rom;
    object_system_init(); object_type_register(1, &type);
    put_template(0x10, 1, 0x20); rom[0x1C] = 10;        /* chain: A -> B -> C */
    put_template(0x20, 1, 0x40); rom[0x2C] = 20;
    put_template(0x40, 1, 0);    rom[0x4C] = 30;
    object_spawn_chain(0x10, &head, &owner);
    CHECK(n_run == 3 && log_run[0] == 10 && log_run[1] == 20 && log_run[2] == 30);      /* each object ran once while the chain was built */
    CHECK(head && head->next && head->next->next && !head->next->next->next);
    n_run = 0; object_run_list(&head, &owner);                                         /* per-frame pass in list order */
    CHECK(n_run == 3 && log_run[0] == 10 && log_run[1] == 20 && log_run[2] == 30);
    /* suspend: the handler becomes the resume method, which restores update and runs it immediately */
    n_run = 0; object_chain_apply(&head, OBJECT_METHOD_SUSPEND, &owner); CHECK(n_run == 0);
    object_run_list(&head, &owner); CHECK(n_run == 3);
    /* destroy the middle object while running: the chain stays intact */
    head->next->handler = t_destroy; n_run = 0; object_run_list(&head, &owner);
    CHECK(n_run == 2 && head->next && !head->next->next);
    object_chain_apply(&head, OBJECT_METHOD_DESTROY, &owner); CHECK(head == 0);        /* destroy everything */
    for (k = 0; k < 300; k++) { Object *o = object_alloc(); CHECK(o != 0); }           /* pool grows beyond 0x80 slots */
    printf(failures ? "%d failures\n" : "object tests ok\n", failures); return failures != 0;
}
