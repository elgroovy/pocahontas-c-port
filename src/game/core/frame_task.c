#include "frame_task.h"
#include "heap.h"

static FrameTask *first_task;       /* descending priority */
static int        run_aborted;      /* RAM -0x3E30: set by code that rebuilds the task list during a callback */

/* ROM 0x7989A frame_callback_register */
FrameTask *frame_task_register(size_t total_size, uint16_t priority, FrameTaskFn fn) {
    FrameTask *task, *at, *last = 0;
    if (total_size < sizeof(FrameTask)) total_size = sizeof(FrameTask);
    task = heap_alloc(total_size);
    if (!task) return 0;
    task->priority = priority; task->fn = fn;
    for (at = first_task; at && priority < at->priority; at = at->next) last = at;   /* insert before the first task with priority <= ours */
    task->prev = last; task->next = at;
    if (at) at->prev = task;
    if (last) last->next = task; else first_task = task;
    return task;
}

/* ROM 0x799A2 frame_callback_unregister */
void frame_task_unregister(FrameTask *task) {
    if (task->prev) task->prev->next = task->next; else first_task = task->next;
    if (task->next) task->next->prev = task->prev;
    heap_free(task);
}

/* ROM 0x7984C frame_callbacks_run: the next task is read before the callback runs, so a callback may unregister itself. */
void frame_task_run_all(void) {
    FrameTask *task = first_task;
    run_aborted = 0;
    while (task) {
        FrameTask *next = task->next;
        if (task->timer) task->timer--;
        task->fn(task);
        if (run_aborted) return;
        task = next;
    }
}

/* stops the callback run after the current task (-0x3E30) */
void frame_task_abort_run(void) { run_aborted = 1; }

/* C only: drops every task on a game restart */
void frame_task_reset(void) {
    while (first_task) frame_task_unregister(first_task);
    run_aborted = 0;
}
