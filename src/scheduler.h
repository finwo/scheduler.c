#ifndef __FINWO_SCHEDULER_H__
#define __FINWO_SCHEDULER_H__

#include <stdint.h>

#define SCHED_YIELD 0
#define SCHED_DONE  1
#define SCHED_ERROR 2

// Feature flags from platform. SCHED_RP2040 forces, PICO_ON_DEVICE
// auto-detects. Code branches on flags only. All are -D overridable.
#if defined(SCHED_RP2040) || (defined(PICO_ON_DEVICE) && PICO_ON_DEVICE)
#ifndef SCHED_HAVE_FDS
#define SCHED_HAVE_FDS 0
#endif
#ifndef SCHED_HAVE_TLS
#define SCHED_HAVE_TLS 0
#endif
#ifndef SCHED_HAVE_SPINLOCK
#define SCHED_HAVE_SPINLOCK 1
#endif
#ifndef SCHED_HAVE_EVENTS
#define SCHED_HAVE_EVENTS 1
#endif
#ifndef SCHED_HAVE_ALARM
#define SCHED_HAVE_ALARM 1
#endif
#ifndef SCHED_DYNAMIC_TASK
#define SCHED_DYNAMIC_TASK 0
#endif
#ifndef SCHED_CLOCK_UPTIME
#define SCHED_CLOCK_UPTIME 1
#endif
#else  // assume POSIX
#ifndef SCHED_HAVE_FDS
#define SCHED_HAVE_FDS 1
#endif
#ifndef SCHED_HAVE_TLS
#define SCHED_HAVE_TLS 1
#endif
#ifndef SCHED_HAVE_SPINLOCK
#define SCHED_HAVE_SPINLOCK 0
#endif
#ifndef SCHED_HAVE_EVENTS
#define SCHED_HAVE_EVENTS 0
#endif
#ifndef SCHED_HAVE_ALARM
#define SCHED_HAVE_ALARM 0
#endif
#ifndef SCHED_DYNAMIC_TASK
#define SCHED_DYNAMIC_TASK 1
#endif
#ifndef SCHED_CLOCK_UPTIME
#define SCHED_CLOCK_UPTIME 0
#endif
#endif

// SCHED_NO_FDS drops the fd layer on POSIX.
#if defined(SCHED_NO_FDS)
#undef SCHED_HAVE_FDS
#define SCHED_HAVE_FDS 0
#endif

// pthreads: on via -pthread (_REENTRANT); SCHED_NO_PTHREAD forces off.
#if defined(SCHED_NO_PTHREAD)
#define SCHED_PTHREAD 0
#elif defined(_REENTRANT)
#define SCHED_PTHREAD 1
#else
#define SCHED_PTHREAD 0
#endif

// Task table size when SCHED_DYNAMIC_TASK is off.
#ifndef SCHED_TASK_LIMIT
#define SCHED_TASK_LIMIT 16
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
#if SCHED_HAVE_FDS
  int    *fds;
  int     nfds;
#endif
};

// One-time setup: initializes the task table and claims scheduler
// resources. Idempotent.
void sched_init(void);

// setup runs here as sched_current_task, before the task is queued. rc < 0
// aborts. SCHED_DONE/SCHED_ERROR or no loop queues the task retired.
// Returns NULL on an abort, allocation failure, or a full static table.
sched_task_t *sched_create(sched_setup_fn setup, sched_loop_fn loop, void *udata);

// Safe from inside the task's own callback and from any thread. 0 on
// success, 1 if not found.
int sched_remove(sched_task_t *task);

// Callable from any number of threads; every caller returns once no live
// task remains, and the last one frees the scheduler state.
int sched_main(void);

#if SCHED_HAVE_FDS
// fds format: [count, fd1, ... fdN], negatives skipped. Copied. Acts on the
// running task. Pass NULL to clear.
int sched_watch(int *fds);
#endif

// Block the task for ms. Returns SCHED_YIELD:
// `return sched_sleep(1000);`
int sched_sleep(int64_t ms);

// ms since epoch, or since boot with SCHED_CLOCK_UPTIME. Same clock as the
// callback timestamp.
int64_t sched_now_ms(void);

#endif  // __FINWO_SCHEDULER_H__
