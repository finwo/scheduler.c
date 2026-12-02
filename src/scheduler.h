#ifndef __FINWO_SCHEDULER_H__
#define __FINWO_SCHEDULER_H__

#include <stdint.h>

#define SCHED_YIELD 0
#define SCHED_DONE  1
#define SCHED_ERROR 2

// pthreads: on via -pthread (_REENTRANT); SCHED_USE_PTHREAD and
// SCHED_NO_PTHREAD override. Without pthreads the build is single threaded.
#if defined(SCHED_USE_PTHREAD)
#define SCHED_PTHREAD 1
#elif defined(SCHED_NO_PTHREAD)
#define SCHED_PTHREAD 0
#elif defined(_REENTRANT)
#define SCHED_PTHREAD 1
#else
#define SCHED_PTHREAD 0
#endif

#if SCHED_PTHREAD
#include <pthread.h>
#endif

typedef struct pt_task pt_task_t;

// One task == one virtual thread.
typedef int (*pt_task_fn)(int64_t timestamp, pt_task_t *task);

struct pt_task {
  pt_task_fn func;   // public
  void      *udata;  // public

  // internal. Handle invalid once the task exits or is removed.
  int  state;
  int  nfds;
  int *fds;
  int  references;  // wait entries and bolt-ons holding this task
  char kill;
};

pt_task_t *sched_create(pt_task_fn fn, void *udata);

// Safe from inside the task's own callback and from any thread. 0 on
// success, 1 if not found.
int sched_remove(pt_task_t *task);

// Callable from any number of threads; every caller returns once no live
// task remains.
int sched_main(void);

// fds format: [count, fd1, ... fdN], negatives skipped. Copied. Acts on the
// running task.
int sched_watch(int *fds);
int sched_unwatch(void);

// Block the task for ms. Returns SCHED_YIELD:
// `return sched_sleep(1000);`
int sched_sleep(int64_t ms);

// Current time in ms since epoch.
int64_t sched_now_ms(void);

// Free all scheduler state. -1 while live tasks exist or sched_main() runs.
int sched_shutdown(void);

#endif  // __FINWO_SCHEDULER_H__
