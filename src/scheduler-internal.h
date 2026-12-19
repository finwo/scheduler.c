#ifndef __FINWO_SCHEDULER_INTERNAL_H__
#define __FINWO_SCHEDULER_INTERNAL_H__

#include <stdbool.h>

#include "scheduler.h"

#if SCHED_HAVE_SPINLOCK || SCHED_HAVE_WFE
#include <hardware/sync.h>
#endif

#if SCHED_CLOCK_UPTIME || SCHED_HAVE_ALARM
#include <hardware/timer.h>
#endif

#if SCHED_HAVE_WATCHDOG
#include <hardware/watchdog.h>
#endif

// Any pthread use: the lock, the condvar idle, or both.
#if SCHED_PTHREAD
#include <pthread.h>
#endif

#if SCHED_HAVE_WFE && SCHED_HAVE_DEBUG
// Cortex-M debug control and status. C_DEBUGEN marks an attached host.
#define SCHED_DHCSR           (*(volatile uint32_t *)0xE000EDF0u)
#define SCHED_DHCSR_C_DEBUGEN (1u << 2)
#endif

// Max cores indexing the per-core state. Mock sync headers raise this.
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

// A parked task's wake condition. `ready` doubles as the task state:
//
//   SCHED_WAIT_FREE     - slot unused and allocatable
//   SCHED_WAIT_RUNNABLE - ready to run
//   SCHED_WAIT_RUNNING  - executing on a core
//   SCHED_WAIT_KILLED   - removal requested, freed once it is off its stack
//   SCHED_WAIT_DELAY    - wake when `value.deadline` (absolute ms) is reached
//   SCHED_WAIT_FD       - wake when `value.fdset` has revents or is due
//   SCHED_WAIT_FD_ARMED - as FD, held by the poller that reports it
//
// Anything at or above SCHED_WAIT_BORDER is a checker called with
// `value.ctx`. Sentinels never reach a function call.
#define SCHED_WAIT_FREE     ((bool (*)(void *))(uintptr_t)0)
#define SCHED_WAIT_RUNNABLE ((bool (*)(void *))(uintptr_t)1)
#define SCHED_WAIT_RUNNING  ((bool (*)(void *))(uintptr_t)2)
#define SCHED_WAIT_KILLED   ((bool (*)(void *))(uintptr_t)3)
#define SCHED_WAIT_DELAY    ((bool (*)(void *))(uintptr_t)4)
#define SCHED_WAIT_FD       ((bool (*)(void *))(uintptr_t)5)
#define SCHED_WAIT_FD_ARMED ((bool (*)(void *))(uintptr_t)6)
#define SCHED_WAIT_BORDER   32

#if SCHED_HAVE_FDS
// Borrowed from the parked task's stack.
struct sched_fd_set {
  struct pollfd *pfds;
  int            n;
  int64_t        deadline;  // absolute ms, 0 = none
};
#endif

struct sched_wait {
  bool (*ready)(void *ctx);
  union {
    void   *ctx;
    int64_t deadline;
#if SCHED_HAVE_FDS
    struct sched_fd_set *fdset;
#endif
  } value;
};

struct sched_task {
  uintptr_t        sp;     // saved stack pointer while suspended
  void            *stack;
  int              refs;   // poller claims and pending joins
  struct sched_wait wait;
};

#if SCHED_DYNAMIC_TASK
// One allocation per SCHED_ARENA_BITS task slots; bit set = allocated.
#define SCHED_ARENA_BITS 64

struct sched_arena {
  uint64_t     used;
  sched_task_t task[SCHED_ARENA_BITS];
};
#endif

// Per-thread (or per-core) scheduler state.
struct sched_ctx {
  sched_task_t *task;      // running task, NULL in the scheduler
  uintptr_t     sched_sp;  // scheduler stack while a task runs
};

struct sched_state {
#if SCHED_DYNAMIC_TASK
  struct sched_arena **arenas;
  int                 narenas;
  int                 cap;
#else
  sched_task_t  tasks[SCHED_TASK_LIMIT];
#endif
  int           alloc;  // slot allocation cursor
  int           rr;     // round-robin claim cursor
  int           live;   // tasks not in TASK_FREE
#if SCHED_HAVE_FDS
  int           idle;   // threads blocked in poll()
  int           wake[2];
#endif
#if SCHED_HAVE_ALARM
  volatile int64_t alarm_at;  // armed alarm deadline, ms; 0 unarmed
#endif
#if !SCHED_HAVE_SPINLOCK
  int           threads;  // threads inside sched_main()
#endif
};

extern struct sched_state sched;

#if SCHED_DYNAMIC_TASK
#define SCHED_NTASKS (sched.narenas * SCHED_ARENA_BITS)

// lock held: every allocated task; break and continue act on the current task
#define SCHED_FOREACH_TASK(t)                                                            \
  for (int sched_a = 0; sched_a < sched.narenas; sched_a++)                              \
    for (uint64_t sched_bits = sched.arenas[sched_a]->used; sched_bits;                  \
         sched_bits &= sched_bits - 1)                                                   \
      for (sched_task_t *t = &sched.arenas[sched_a]->task[__builtin_ctzll(sched_bits)];  \
           t; t = NULL)
#else
#define SCHED_NTASKS (SCHED_TASK_LIMIT)

#define SCHED_FOREACH_TASK(t) \
  for (sched_task_t *t = sched.tasks; t < sched.tasks + SCHED_TASK_LIMIT; t++)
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

#if SCHED_HAVE_TLS
extern SCHED_TLS struct sched_ctx sched_ctx_slot;
#define sched_self() (&sched_ctx_slot)
#else
extern struct sched_ctx sched_ctx_slot[SCHED_MAX_CORES];
#define sched_self() (&sched_ctx_slot[get_core_num()])
#endif

// Wake idle pollers, event waiters or blocked scheduler threads.
void sched_wake(void);

// Park the current task until its wait condition is met. -1 outside a task.
int sched_await(struct sched_wait *wait);

#endif  // __FINWO_SCHEDULER_INTERNAL_H__
