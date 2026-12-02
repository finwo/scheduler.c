# scheduler - Minimal Cooperative Task Scheduler in C

A lightweight scheduler for Unix-like systems. Every task is a virtual
thread: it runs until it returns, and parks itself on file descriptors,
deadlines or semaphores. Any number of system threads can run the
scheduler and pick up tasks.

```c
#include "src/scheduler.h"
#include <stdio.h>

static int greet(int64_t ts, pt_task_t *task) {
  (void)ts; (void)task;
  printf("Hello, world!\n");
  return SCHED_DONE;
}

int main(void) {
  sched_create(greet, NULL);
  sched_main();
  sched_shutdown();
  return 0;
}
```

Compile and run:

```sh
gcc -o greet examples/example_basic.c src/scheduler.c && ./greet
# Hello, world!
```

## Features

- **Cooperative multitasking**: many tasks on one thread, no per-task stacks
- **Optional threading**: any number of system threads pick up tasks with `-pthread`
- **Event driven I/O**: tasks park on file descriptors and wake when they are ready
- **Timers**: park a task for a number of milliseconds, no polling
- **Semaphores**: optional module for signalling between tasks and threads
- **No dependencies**: C99 and `poll(2)`, pthreads optional
- **Small**: one core source file

## Installation

### With dep (recommended)

```sh
dep add finwo/scheduler
```

### As a git submodule

```sh
git submodule add https://github.com/finwo/scheduler.c.git scheduler
```

Include `scheduler/config.mk` from your Makefile and add the include path.

### Manual

Copy `src/scheduler.c`, `src/scheduler.h` and `src/scheduler-internal.h`
into your project. Add `src/sched-sem.c` and `src/sched-sem.h` only if you
use semaphores.

## Building

Requires C99 with thread-local storage support: every C11 compiler has
`_Thread_local`, GCC and Clang provide `__thread`. pthreads are enabled
automatically when compiling with `-pthread` (or any build that defines
`_REENTRANT`). Override with:

- `-DSCHED_USE_PTHREAD`: force pthread support on
- `-DSCHED_NO_PTHREAD`: force it off, single threaded only

## API Reference

### Status Codes

| Macro | Value | Meaning |
|---|---|---|
| `SCHED_YIELD` | 0 | Task yields; it will be run again when its next wait condition is met |
| `SCHED_DONE` | 1 | Task finished; the scheduler frees it |
| `SCHED_ERROR` | 2 | Task failed; the scheduler frees it |

### Task callback

```c
typedef int (*pt_task_fn)(int64_t timestamp, pt_task_t *task);
```

`timestamp` is the current time in milliseconds since epoch. `task` is the
task handle, `task->udata` is whatever was passed to `sched_create`.
Inside the callback, `sched_current_task` refers to the same task; the
task-scoped helpers below use it implicitly.

### `sched_create`

```c
pt_task_t *sched_create(pt_task_fn fn, void *udata);
```

Register a task. It becomes runnable immediately and is picked up in
round-robin order. Returns the handle, or NULL when `fn` is NULL or on
allocation failure.

### `sched_remove`

```c
int sched_remove(pt_task_t *task);
```

Remove a task. Safe from inside the task's own callback and from any
thread, including removing a task that is currently running on another
thread. Returns 0 on success, 1 when the task already exited.

The handle is invalid once the task has exited or is removed.

### `sched_main`

```c
int sched_main(void);
```

Run the scheduler. Callable from any number of threads at once; each
claims and executes tasks, and every caller returns once no live task
remains, or -1 when the wake pipe cannot be created.

When nothing is runnable, idle threads block in `poll()` over the watched
fds and the next deadline. A wake byte, written only while threads are
idle, releases all of them.

### `sched_watch` / `sched_unwatch`

```c
int sched_watch(int *fds);
int sched_unwatch(void);
```

Park the current task until one of the fds is readable. The array format
is `[count, fd1, ..., fdN]`, negative entries are skipped, and the array is
copied. `sched_unwatch()` clears the interest set.

Watching takes effect at the task's next yield. Returning `SCHED_YIELD`
from the callback with watched fds parks the task automatically.

```c
static int reader(int64_t ts, pt_task_t *task) {
  int fds[2] = {1, ctx->fd};
  sched_watch(fds);
  return SCHED_YIELD;   // runs again when ctx->fd is readable
}
```

Calling either outside a task callback returns -1.

### `sched_sleep`

```c
int sched_sleep(int64_t ms);
```

Park the current task for `ms` milliseconds and return `SCHED_YIELD`, so
a timed wait is the whole callback body:

```c
return sched_sleep(1000);
```

Returns `SCHED_ERROR` for a negative delay or when called outside a
callback.

### `sched_now_ms`

```c
int64_t sched_now_ms(void);
```

Current time in milliseconds since epoch, the same clock the scheduler
passes to callbacks.

### `sched_shutdown`

```c
int sched_shutdown(void);
```

Free all scheduler state and reset it, so a later `sched_create` starts a
fresh scheduler in the same process. Returns -1 while live tasks exist or
a thread is inside `sched_main()`.

## Semaphores

A bolt-on in `src/sched-sem.c`, include `src/sched-sem.h` when you want
them. Semaphores are process-wide and may be waited on and signaled from
any thread.

```c
#include "src/sched-sem.h"

struct sched_sem sem;
sched_sem_init(&sem, 0);
```

| Function | Meaning |
|---|---|
| `sched_sem_signal(sem, amount)` | Add units, wake all current waiters |
| `sched_sem_consume(sem, amount)` | Take up to `amount` units; parks the task and returns 0 when empty |
| `sched_sem_wait(sem)` | Macro: consume 1 unit, or yield with `SCHED_YIELD` |

Waiting tasks re-check on wake and sign up again when the signal did not
cover them:

```c
static int consumer(int64_t ts, pt_task_t *task) {
  sched_sem_wait(&ctx->sem);
  // consumed one unit here
  return SCHED_YIELD;
}
```

Semaphores may be signaled from any thread. Do not signal one after
`sched_shutdown()` while it still references tasks from that scheduler
run.

## Examples

| Example | Demonstrates |
|---|---|
| [example_basic.c](examples/example_basic.c) | Minimal one-shot task |
| [example_periodic.c](examples/example_periodic.c) | Timed task with `sched_sleep` |
| [example_io.c](examples/example_io.c) | I/O wait on a pipe |
| [example_removal.c](examples/example_removal.c) | A task spawning and removing its child |
| [example_multi.c](examples/example_multi.c) | Multiple tasks sharing state |
| [example_sem.c](examples/example_sem.c) | Semaphore producer and consumer |
| [example_threads.c](examples/example_threads.c) | Four system threads picking up tasks |

Build them with `make -C examples`.

## Architecture

One scheduler per process:

- **Task list**: an array plus a round-robin cursor.
- **States**: `RUNNABLE`, `RUNNING`, `WAITING`, `FREE`, and the state alone says whether a task is parked.
- **Runnable counter**: the claim scan only runs while it is non-zero.
- **Live counter**: `sched_main` returns when it reaches zero.
- **Wait index**: sorted arrays of `{key, tasks[]}`, binary searched, every entry holding a reference on its task.
- **Idle polling**: idle threads block in `poll()` over the fd index and the next deadline.
- **Workers**: claim under the lock, run and update state outside it.
- **Waking**: woken tasks always re-enter their callback from the top, so redundant wakeups are expected.
- **Freeing**: the claim loop releases a `FREE` slot once its references reach zero.

The entire scheduling state is behind one mutex. Callbacks run in parallel
across threads; scheduling decisions are serialized, which keeps the
critical sections short.

## Memory Management

| Who allocates | Who frees | Notes |
|---|---|---|
| `pt_task_t` | scheduler | Freed after the task exits and no semaphore references it |
| `task->udata` | caller | The scheduler never touches it |
| `struct sched_sem` and its waits | caller / scheduler | The semaphore is caller-owned; its waiter array is internal |

## Threading contract

- Any number of threads may call `sched_main()`; each returns when the task
  list drains
- `sched_watch`, `sched_unwatch` and `sched_sleep` only work inside the
  task's own callback
- `sched_create` and `sched_remove` may be called from any thread
- Everything else is safe to call concurrently

## Limitations

- **One task universe per process.** Logical programs sharing a binary share the task list, the worker threads and the "returns when empty" condition. `sched_shutdown` is available for tests that need a fresh start.
- **Cooperative.** A callback that blocks or spins stalls one worker; nothing preempts it.
- **No priorities.** All runnable tasks are picked up in round-robin order.
- **Blocking syscalls in callbacks** hold a worker, so use the watch helpers instead of blocking reads.

## License

See [LICENSE.md](LICENSE.md). ISC-style license, free to use, copy,
modify and distribute with attribution.
