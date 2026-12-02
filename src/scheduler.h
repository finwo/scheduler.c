#ifndef __FINWO_SCHEDULER_H__
#define __FINWO_SCHEDULER_H__

#include <stdint.h>

#define SCHED_YIELD 0
#define SCHED_DONE  1
#define SCHED_ERROR 2

// pthreads: on via -pthread (_REENTRANT); SCHED_NO_PTHREAD forces off.
#if defined(SCHED_NO_PTHREAD)
#define SCHED_PTHREAD 0
#elif defined(_REENTRANT)
#define SCHED_PTHREAD 1
#else
#define SCHED_PTHREAD 0
#endif

typedef struct sched_task sched_task_t;

// One task == one virtual thread.
typedef int (*sched_setup_fn)(int64_t timestamp, sched_task_t *task);
typedef int (*sched_loop_fn)(int64_t timestamp, sched_task_t *task);

struct sched_task {
  sched_loop_fn fn;     // public
  void         *udata;  // public

  // internal. Handle invalid once the task exits or is removed.
  int     state;
  int     references;  // bolt-ons holding this task
  int64_t deadline;    // >0 deadline, -1 no timeout, 0 not parked
  int    *fds;
  int     nfds;
};

// setup runs here as sched_current_task, before the task is queued. rc < 0
// aborts. SCHED_DONE/SCHED_ERROR or no loop queues the task retired.
sched_task_t *sched_create(sched_setup_fn setup, sched_loop_fn loop, void *udata);

// Safe from inside the task's own callback and from any thread. 0 on
// success, 1 if not found.
int sched_remove(sched_task_t *task);

// Callable from any number of threads; every caller returns once no live
// task remains, and the last one frees the scheduler state.
int sched_main(void);

// fds format: [count, fd1, ... fdN], negatives skipped. Copied. Acts on the
// running task. Pass NULL to clear.
int sched_watch(int *fds);

// Block the task for ms. Returns SCHED_YIELD:
// `return sched_sleep(1000);`
int sched_sleep(int64_t ms);

// Current time in ms since epoch.
int64_t sched_now_ms(void);

#endif  // __FINWO_SCHEDULER_H__
