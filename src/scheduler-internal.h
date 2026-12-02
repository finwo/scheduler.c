#ifndef __FINWO_SCHEDULER_INTERNAL_H__
#define __FINWO_SCHEDULER_INTERNAL_H__

#include "scheduler.h"

#if SCHED_HAVE_SPINLOCK
#include <hardware/sync.h>
#endif

#if SCHED_CLOCK_UPTIME || SCHED_HAVE_ALARM
#include <hardware/timer.h>
#endif

#if SCHED_PTHREAD && !SCHED_HAVE_SPINLOCK
#include <pthread.h>
#endif

// Max cores indexing sched_current. Mock sync headers raise this.
#ifndef SCHED_MAX_CORES
#define SCHED_MAX_CORES 2
#endif

#if SCHED_HAVE_TLS
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define SCHED_TLS _Thread_local
#elif defined(_MSC_VER)
#define SCHED_TLS __declspec(thread)
#else
#define SCHED_TLS __thread
#endif
#endif

#define TASK_RUNNABLE 0
#define TASK_RUNNING  1
#define TASK_WAITING  2
#define TASK_KILLED   3
#define TASK_FREE     4

struct sched_state {
#if SCHED_DYNAMIC_TASK
  sched_task_t **tasks;
  int         ntasks;  // slots in use, including exited tasks awaiting free
  int         cap;
  int         threads; // threads inside sched_main()
#else
  int         alloc;   // round-robin slot allocation cursor
#endif
  int         rr;      // round-robin claim cursor
  int         live;    // tasks not in TASK_FREE
#if SCHED_HAVE_FDS
  int         idle;    // threads blocked in poll()
  int         wake[2];
#endif
#if SCHED_HAVE_ALARM
  volatile int64_t alarm_at;  // armed alarm deadline, ms; 0 unarmed
#endif
};

extern struct sched_state sched;

#if !SCHED_DYNAMIC_TASK
extern sched_task_t sched_table[SCHED_TASK_LIMIT];

#define SCHED_NTASKS SCHED_TASK_LIMIT
#define SCHED_TASK(i) (&sched_table[i])
#else
#define SCHED_NTASKS sched.ntasks
#define SCHED_TASK(i) sched.tasks[i]
#endif

#if SCHED_HAVE_FDS
#define SCHED_PARKED(t) ((t)->nfds > 0 || (t)->deadline != 0)
#else
#define SCHED_PARKED(t) ((t)->deadline != 0)
#endif

#if SCHED_HAVE_SPINLOCK
extern spin_lock_t *sched_spinlock;
extern uint32_t     sched_irq_flags[SCHED_MAX_CORES];

#define SCHED_LOCK()   (sched_irq_flags[get_core_num()] = spin_lock_blocking(sched_spinlock))
#define SCHED_UNLOCK() spin_unlock(sched_spinlock, sched_irq_flags[get_core_num()])
#elif SCHED_PTHREAD
extern pthread_mutex_t sched_lock;

#define SCHED_LOCK()   pthread_mutex_lock(&sched_lock)
#define SCHED_UNLOCK() pthread_mutex_unlock(&sched_lock)
#else
#define SCHED_LOCK()   ((void)0)
#define SCHED_UNLOCK() ((void)0)
#endif

// Task executing on this thread or core.
#if SCHED_HAVE_TLS
extern SCHED_TLS sched_task_t *sched_current_task;
#else
extern sched_task_t *sched_current[SCHED_MAX_CORES];
#define sched_current_task (sched_current[get_core_num()])
#endif

// Move a waiting task to runnable; no-op for any other state.
void sched_wake_task(sched_task_t *task);

// Wake idle pollers or event waiters.
void sched_wake(void);

#endif  // __FINWO_SCHEDULER_INTERNAL_H__
