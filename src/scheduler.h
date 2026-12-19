#ifndef __FINWO_SCHEDULER_H__
#define __FINWO_SCHEDULER_H__

#include <stddef.h>
#include <stdint.h>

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
#ifndef SCHED_HAVE_WFE
#define SCHED_HAVE_WFE 1
#endif
#ifndef SCHED_HAVE_DEBUG
#define SCHED_HAVE_DEBUG 1
#endif
#ifndef SCHED_HAVE_WATCHDOG
#define SCHED_HAVE_WATCHDOG 1
#endif
#ifndef SCHED_HAVE_ALARM
#define SCHED_HAVE_ALARM 1
#endif
#ifndef SCHED_HAVE_NANOSLEEP
#define SCHED_HAVE_NANOSLEEP 0
#endif
#ifndef SCHED_CLOCK_UPTIME
#define SCHED_CLOCK_UPTIME 1
#endif
#ifndef SCHED_DYNAMIC_TASK
#define SCHED_DYNAMIC_TASK 0
#endif
#ifndef SCHED_STACK_SIZE_DEFAULT
#define SCHED_STACK_SIZE_DEFAULT 256
#endif
#ifndef SCHED_TASK_LIMIT
#define SCHED_TASK_LIMIT 16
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
#ifndef SCHED_HAVE_WFE
#define SCHED_HAVE_WFE 0
#endif
#ifndef SCHED_HAVE_DEBUG
#define SCHED_HAVE_DEBUG 0
#endif
#ifndef SCHED_HAVE_WATCHDOG
#define SCHED_HAVE_WATCHDOG 0
#endif
#ifndef SCHED_HAVE_ALARM
#define SCHED_HAVE_ALARM 0
#endif
#ifndef SCHED_HAVE_NANOSLEEP
#define SCHED_HAVE_NANOSLEEP 1
#endif
#ifndef SCHED_CLOCK_UPTIME
#define SCHED_CLOCK_UPTIME 0
#endif
#ifndef SCHED_DYNAMIC_TASK
#define SCHED_DYNAMIC_TASK 1
#endif
#ifndef SCHED_STACK_SIZE_DEFAULT
#define SCHED_STACK_SIZE_DEFAULT 32768
#endif
#ifndef SCHED_TASK_LIMIT
#define SCHED_TASK_LIMIT 64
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

// The idle wait, exactly one, in order of preference. Each name is the
// mechanism it uses.
#if SCHED_HAVE_FDS
#define SCHED_IDLE_POLL 1  // poll() task fds and a wake pipe
#elif SCHED_HAVE_WFE
#define SCHED_IDLE_WFE 1  // __wfe, an armed alarm breaks it
#elif SCHED_PTHREAD
#define SCHED_IDLE_COND 1  // condvar on the scheduler lock
#elif SCHED_HAVE_NANOSLEEP
#define SCHED_IDLE_NANOSLEEP 1  // nanosleep to the nearest deadline
#else
#error "scheduler: no idle wait; enable SCHED_HAVE_FDS, SCHED_HAVE_WFE,"\
       " SCHED_HAVE_NANOSLEEP or pthreads"
#endif

typedef struct sched_task sched_task_t;

// A task is a stack and an entry point. It runs until it awaits.
typedef void (*sched_task_fn)(void *udata);

struct sched_opts {
  size_t stack_size;  // 0 = SCHED_STACK_SIZE_DEFAULT
  void  *udata;
};

// One-time setup: claims the lock, alarm and any platform resources.
// No-op on POSIX. Idempotent.
void sched_init(void);

// Add a task. `opts` may be NULL for defaults. Returns NULL when the task
// table or the stack allocation is exhausted.
sched_task_t *sched_create(sched_task_fn entry, const struct sched_opts *opts);

// Add a task with the default stack size.
sched_task_t *sched_spawn(sched_task_fn entry, void *udata);

// Remove a task. Safe from any task and any thread. Returns 1 if it was
// already gone.
int sched_remove(sched_task_t *task);

// Park until the task has finished. 0 on success, -1 on an invalid handle
// or when called outside a task. The handle stays valid while a join is
// pending; after the task exits and every joiner returned it is gone.
int sched_join(sched_task_t *task);

// Run tasks on this thread/core. Returns when no task is live.
int sched_main(void);

// Give up the core, stay runnable. Named cede because sched_yield is a
// POSIX symbol.
void sched_cede(void);

// Park the task for at least ms milliseconds. 0 on success, -1 outside a
// task.
int sched_delay(int64_t ms);

#if SCHED_HAVE_FDS
struct pollfd;

// Park until a member has revents or the deadline passes. Revents are
// written for every member. Returns the ready count, 0 on deadline, -1
// outside a task or for a bad set. timeout_ms: -1 none, 0 scans once.
int sched_fd_set_await(struct pollfd *pfds, int n, int timeout_ms);

// One-member shorthand for sched_fd_set_await.
int sched_fd_await(int fd, short events);
#endif

// ms since epoch, or since boot with SCHED_CLOCK_UPTIME.
int64_t sched_now_ms(void);

#endif  // __FINWO_SCHEDULER_H__
