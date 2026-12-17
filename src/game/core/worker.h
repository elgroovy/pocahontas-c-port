/* Background jobs (ROM 0x1E9C worker_init, 0x1EC8 worker_yield, 0x1F04 worker_main_loop). The original is a second 68000 stack that runs queued
 * jobs (decompression, loads) while the main code waits for the frame. Here queued jobs run to completion at the next yield. */
#ifndef WORKER_H
#define WORKER_H

typedef void (*WorkerJobFn)(void *arg);
void worker_init(void);                             /* drops queued jobs */
void worker_job_add(WorkerJobFn fn, void *arg);
void worker_yield(void);                            /* runs every queued job */
unsigned worker_pending(void);
#endif
