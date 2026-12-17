#include "core/worker.h"

enum { JOBS_MAX = 32 };
typedef struct Job { WorkerJobFn fn; void *arg; } Job;
static Job jobs[JOBS_MAX];
static unsigned head, count;

/* ROM 0x1E9C: starts the cooperative worker task */
void worker_init(void) { head = count = 0; }
/* true while a job is queued */
unsigned worker_pending(void) { return count; }
/* queues a job for the worker */
void worker_job_add(WorkerJobFn fn, void *arg) {
    if (count == JOBS_MAX) return;
    jobs[(head + count) % JOBS_MAX].fn = fn; jobs[(head + count) % JOBS_MAX].arg = arg; count++;
}
/* ROM 0x1EC8: the worker gives up the rest of the frame */
void worker_yield(void) {
    while (count) { Job j = jobs[head]; head = (head + 1) % JOBS_MAX; count--; j.fn(j.arg); }
}
