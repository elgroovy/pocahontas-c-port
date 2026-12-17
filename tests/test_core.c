/* Tests of src/game/core against values derived from the ROM disassembly. build+run: tools\build_tests.bat */
#include <stdio.h>
#include "core/random.h"
#include "core/dlist.h"
#include "core/pool.h"
#include "core/frame_task.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void test_random(void) {
    static const unsigned seq[][2] = { {2,1}, {3,2}, {100,95}, {256,134}, {7,1}, {30,7}, {150,135}, {200,180}, {100,2}, {65535,37436},
        {1,0}, {5,3}, {6,3}, {8,6}, {10,8}, {12,4}, {3,0}, {3,1}, {3,2}, {3,0} };
    size_t i; random_seed_init();
    for (i = 0; i < sizeof seq / sizeof seq[0]; i++) CHECK(random_below((uint16_t)seq[i][0]) == seq[i][1]);
    CHECK(random_below(0) == 0);
}
typedef struct { DListNode link; int v; } Item;
static void test_dlist(void) {
    DList l = {0}; Item a = {{0,0},1}, b = {{0,0},2}, c = {{0,0},3};
    dlist_push_front(&l, &a.link); dlist_push_front(&l, &b.link); dlist_push_front(&l, &c.link);   /* c b a */
    CHECK(l.head == &c.link && c.link.next == &b.link && b.link.next == &a.link && a.link.next == 0);
    dlist_remove(&l, &b.link); CHECK(c.link.next == &a.link && a.link.prev == &c.link);
    dlist_remove(&l, &c.link); CHECK(l.head == &a.link && a.link.prev == 0);
    dlist_remove(&l, &a.link); CHECK(l.head == 0);
}
static void test_pool(void) {
    Pool p; void *s[40]; int i; pool_init(&p, 2, 32);
    for (i = 0; i < 40; i++) { s[i] = pool_alloc(&p); CHECK(s[i] != 0); }      /* forces growth past the initial two slots */
    for (i = 0; i < 40; i++) pool_free(&p, s[i]);
    CHECK(pool_alloc(&p) != 0); pool_destroy(&p);
}
static int order[8], n_order;
static void t1(FrameTask *t) { (void)t; order[n_order++] = 1; }
static void t2(FrameTask *t) { (void)t; order[n_order++] = 2; }
static void t3(FrameTask *t) { order[n_order++] = 3; frame_task_unregister(t); }
static void test_tasks(void) {
    frame_task_register(0, 5, t1); frame_task_register(0, 9, t2); frame_task_register(0, 5, t3);
    frame_task_run_all();                      /* 9 first, then the newer of the two priority-5 tasks (t3, which removes itself), then t1 */
    CHECK(n_order == 3 && order[0] == 2 && order[1] == 3 && order[2] == 1);
    n_order = 0; frame_task_run_all(); CHECK(n_order == 2 && order[0] == 2 && order[1] == 1);
    frame_task_reset();
}
int main(void) { test_random(); test_dlist(); test_pool(); test_tasks(); printf(failures ? "%d failures\n" : "core tests ok\n", failures); return failures != 0; }
