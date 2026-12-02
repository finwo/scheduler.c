# scheduler

A lightweight cooperative event-loop scheduler. Thread-safe, I/O multiplexing, basic timers included

```c
#include "src/scheduler.h"
#include <stdio.h>

static int greet(int64_t ts, sched_task_t *task) {
  (void)ts; (void)task;
  printf("Hello, world!\n");
  return SCHED_DONE;
}

int main(void) {
  sched_create(NULL, greet, NULL);
  sched_main();
  return 0;
}
```

```sh
gcc -o greet examples/example_basic.c src/scheduler.c && ./greet
```

## Features

- Tasks on one thread, no per-task stacks
- Optional multithreading with `-pthread`
- Optional semaphores
- C99 and `poll(2)`, no other dependencies

## Installation

### With dep (recommended)

```sh
dep add finwo/scheduler
```

### As a git submodule

```sh
git submodule add https://github.com/finwo/scheduler.c.git scheduler
```

Include `scheduler/export.mk` from your Makefile and add the include path.

### Manual

Copy `src/scheduler.c`, `src/scheduler.h` and `src/scheduler-internal.h`
into your project. Add `src/sched-sem.c` and `src/sched-sem.h` only if you
use semaphores.

## Building

Requires C99 with TLS support (`__thread` on GCC/Clang). `-pthread` enables
multithreading; `-DSCHED_NO_PTHREAD` forces it off.

## API Reference

### Status Codes

| Macro         | Value | Meaning                                         |
|---------------|-------|-------------------------------------------------|
| `SCHED_YIELD` | 0     | Yield; run again when the wait condition is met |
| `SCHED_DONE`  | 1     | Finished; the scheduler frees the task          |
| `SCHED_ERROR` | 2     | Failed; the scheduler frees the task            |

### Setup and loop

```c
typedef int (*sched_setup_fn)(int64_t timestamp, sched_task_t *task);
typedef int (*sched_loop_fn)(int64_t timestamp, sched_task_t *task);
```

`timestamp` is the current time in milliseconds since epoch. `task->udata`
is whatever was passed to `sched_create`. `setup` runs once, `loop` runs
until it returns non-zero.

### `sched_create`

```c
sched_task_t *sched_create(sched_setup_fn setup, sched_loop_fn loop,
                           void *udata);
```

Add a task. At least one of `setup`/`loop` is required. `setup` runs inside
this call with `sched_current_task` set to the new task; a return below 0
aborts. `SCHED_DONE`, `SCHED_ERROR` or a missing `loop` queues the task
retired, so `loop` never runs. Returns NULL on an abort or allocation
failure.

### `sched_remove`

```c
int sched_remove(sched_task_t *task);
```

Remove a task. Safe from any thread and from the task's own callback.
Returns 1 if it already exited. The handle is invalid afterwards.

### `sched_main`

```c
int sched_main(void);
```

Run tasks from any number of threads. Each returns when no tasks remain;
the last one frees the scheduler state. Returns -1 if the wake pipe cannot
be created.

### `sched_watch`

```c
int sched_watch(int *fds);
```

Park the current task until one of the fds is readable. Format is
`[count, fd1, ..., fdN]`, negative entries are skipped and the array is
copied. Pass NULL to clear the set. Returns -1 outside a callback.

```c
static int reader(int64_t ts, sched_task_t *task) {
  int fds[2] = {1, ctx->fd};
  sched_watch(fds);
  return SCHED_YIELD;
}
```

### `sched_sleep`

```c
int sched_sleep(int64_t ms);
```

Park the current task for `ms` milliseconds. Returns `SCHED_YIELD`, so use
it as `return sched_sleep(1000);`. Returns `SCHED_ERROR` on a negative
delay or outside a callback.

### `sched_now_ms`

```c
int64_t sched_now_ms(void);
```

Milliseconds since epoch, the same clock as the callback timestamp.

## Semaphores

A bolt-on in `src/sched-sem.c`.

```c
#include "src/sched-sem.h"

struct sched_sem sem;
sched_sem_init(&sem, 0);
```

| Function                         | Meaning                                                            |
|----------------------------------|--------------------------------------------------------------------|
| `sched_sem_signal(sem, amount)`  | Add units, wake all current waiters                                |
| `sched_sem_consume(sem, amount)` | Take up to `amount` units; parks the task and returns 0 when empty |
| `sched_sem_wait(sem)`            | Consume 1 unit, or yield                                           |

```c
static int consumer(int64_t ts, sched_task_t *task) {
  sched_sem_wait(&ctx->sem);
  return SCHED_YIELD;
}
```

## Examples

| Example                                           | Demonstrates                           |
|---------------------------------------------------|----------------------------------------|
| [example_basic.c](examples/example_basic.c)       | Minimal one-shot task                  |
| [example_periodic.c](examples/example_periodic.c) | Timed task with `sched_sleep`          |
| [example_io.c](examples/example_io.c)             | I/O wait on a pipe                     |
| [example_removal.c](examples/example_removal.c)   | A task spawning and removing its child |
| [example_multi.c](examples/example_multi.c)       | Multiple tasks sharing state           |
| [example_sem.c](examples/example_sem.c)           | Semaphore producer and consumer        |
| [example_threads.c](examples/example_threads.c)   | Four system threads picking up tasks   |

Build with `make -C examples`.

## Architecture

- Task array with a round-robin cursor; states are `RUNNABLE`, `RUNNING`, `WAITING`, `KILLED` and `FREE`.
- Each task holds its watched fds and deadline; idle threads poll waiting tasks and the nearest deadline.
- The claim loop frees `FREE` slots at zero references.

## License

See [LICENSE.md](LICENSE.md). FGPL license.
