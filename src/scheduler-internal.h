#ifndef __FINWO_SCHEDULER_INTERNAL_H__
#define __FINWO_SCHEDULER_INTERNAL_H__

#include <unistd.h>

#include "scheduler.h"

#if SCHED_PTHREAD
#include <pthread.h>
#endif

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define SCHED_TLS _Thread_local
#elif defined(_MSC_VER)
#define SCHED_TLS __declspec(thread)
#else
#define SCHED_TLS __thread
#endif

#define TASK_RUNNABLE 0
#define TASK_RUNNING  1
#define TASK_WAITING  2
#define TASK_KILLED   3
#define TASK_FREE     4

// Sorted by key: a file descriptor in the fd index, a deadline in the
// delay index. Every listed entry holds a reference on the task.
struct sched_wait {
  int64_t     key;
  pt_task_t **tasks;
  int         n;
  int         cap;
};

struct sched_state {
  pt_task_t **tasks;
  int         ntasks;  // slots in use, including exited tasks awaiting free
  int         cap;
  int         rr;        // round-robin claim cursor
  int         runnable;  // tasks in TASK_RUNNABLE
  int         live;      // tasks not in TASK_FREE
  int         idle;      // threads blocked in poll()
  int         threads;   // threads inside sched_main()

  struct sched_wait *fds;
  int                fds_n;
  int                fds_cap;
  struct sched_wait *delays;
  int                delays_n;
  int                delays_cap;

  int wake[2];

#if SCHED_PTHREAD
  pthread_mutex_t lock;
#endif
};

extern struct sched_state sched;

// Task currently executing on this thread, around each callback.
extern SCHED_TLS pt_task_t *sched_current_task;

// Move a waiting task to runnable; no-op for any other state.
void sched_wake_task(pt_task_t *task);

#if SCHED_PTHREAD
#define SCHED_LOCK()   pthread_mutex_lock(&sched.lock)
#define SCHED_UNLOCK() pthread_mutex_unlock(&sched.lock)
#else
#define SCHED_LOCK()   ((void)0)
#define SCHED_UNLOCK() ((void)0)
#endif

// Interrupt threads blocked in poll(); one byte wakes all of them.
static inline void sched_wake(void) {
  if (!sched.idle) return;
  char c = 1;
  if (write(sched.wake[1], &c, 1) < 0) {
  }
}

#endif  // __FINWO_SCHEDULER_INTERNAL_H__
