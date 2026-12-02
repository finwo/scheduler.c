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

struct sched_state {
  sched_task_t **tasks;
  int         ntasks;  // slots in use, including exited tasks awaiting free
  int         cap;
  int         rr;      // round-robin claim cursor
  int         live;    // tasks not in TASK_FREE
  int         idle;    // threads blocked in poll()
  int         threads;

  int wake[2];
};

extern struct sched_state sched;

#if SCHED_PTHREAD
extern pthread_mutex_t sched_lock;

#define SCHED_LOCK()   pthread_mutex_lock(&sched_lock)
#define SCHED_UNLOCK() pthread_mutex_unlock(&sched_lock)
#else
#define SCHED_LOCK()   ((void)0)
#define SCHED_UNLOCK() ((void)0)
#endif

// Task currently executing on this thread, around each callback.
extern SCHED_TLS sched_task_t *sched_current_task;

// Move a waiting task to runnable; no-op for any other state.
void sched_wake_task(sched_task_t *task);

// Interrupt threads blocked in poll(); one byte wakes all of them.
void sched_wake(void);

#endif  // __FINWO_SCHEDULER_INTERNAL_H__
