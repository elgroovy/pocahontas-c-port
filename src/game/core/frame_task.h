/* Per-frame callback tasks (ROM 0x7989A frame_callback_register, 0x799A2 frame_callback_unregister, 0x7984C frame_callbacks_run).
 * A task is a heap block that starts with a FrameTask header; the task's own state follows in the same block. Tasks run once per
 * frame in descending priority; the callback may replace itself (task->fn = next_state) or unregister itself. */
#ifndef FRAME_TASK_H
#define FRAME_TASK_H
#include <stddef.h>
#include <stdint.h>

typedef struct FrameTask FrameTask;
typedef void (*FrameTaskFn)(FrameTask *task);

struct FrameTask {
    FrameTask  *next, *prev;
    uint16_t    priority;       /* higher runs first; later registrations run before older ones of equal priority */
    uint16_t    timer;          /* decremented once per frame while non-zero (original +6) */
    uint16_t    spare;          /* original +8, used by a few tasks */
    FrameTaskFn fn;             /* current state function (original +0xA; "-4(a4)" in the disassembly) */
};

/* Allocates a zeroed task of total_size bytes (>= sizeof(FrameTask); put the task state in a struct whose first member is FrameTask). */
FrameTask *frame_task_register(size_t total_size, uint16_t priority, FrameTaskFn fn);
void       frame_task_unregister(FrameTask *task);
void       frame_task_run_all(void);          /* ROM 0x7984C */
void       frame_task_abort_run(void);        /* sets the 'stop after the current callback' flag (-0x3E30) */
void       frame_task_reset(void);            /* drops every task (game restart) */
#endif
