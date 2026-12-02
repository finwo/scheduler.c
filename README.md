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
- Scales down to the rp2040: static task table, spin lock, WFE idle, alarm timers
- C99, no dependencies beyond the platform layer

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

C99. POSIX builds use `poll(2)` and TLS for the fd layer. `-pthread` enables
multithreading; `-DSCHED_NO_PTHREAD` forces it off; `-DSCHED_NO_FDS` drops
the fd layer. rp2040 auto-detects via `PICO_ON_DEVICE` or forces with
`-DSCHED_RP2040`; there `sched_init()` must run first. See [Targets](#targets).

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

`timestamp` is the current time in milliseconds (`sched_now_ms`): since
epoch on POSIX, since boot where there is no clock. `task->udata`
is whatever was passed to `sched_create`. `setup` runs once, `loop` runs
until it returns non-zero.

### `sched_init`

```c
void sched_init(void);
```

One-time setup: initializes the task table and claims scheduler resources.
Idempotent.

### `sched_create`

```c
sched_task_t *sched_create(sched_setup_fn setup, sched_loop_fn loop,
                           void *udata);
```

Add a task. At least one of `setup`/`loop` is required. `setup` runs inside
this call with `sched_current_task` set to the new task; a return below 0
aborts. `SCHED_DONE`, `SCHED_ERROR` or a missing `loop` queues the task
retired, so `loop` never runs. Returns NULL on an abort, allocation failure,
or a full task table.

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

POSIX builds only; the symbol does not exist when `SCHED_HAVE_FDS` is off.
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

Milliseconds since epoch on POSIX, since boot on targets without a clock.
The same clock as the callback timestamp.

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

Static-table targets (rp2040) keep at most `SCHED_SEM_WAITERS` (default 2)
parked waiters per semaphore; more waiters than slots means `consume`
returns 0 without parking. Raise the define if a semaphore is waited on by
more than two tasks. POSIX builds grow the waiter list dynamically.

## Targets

`scheduler.h` derives feature flags from the detected platform; the code
branches on the flags only.

| Flag                     | POSIX | rp2040                                     |
|--------------------------|-------|--------------------------------------------|
| `SCHED_HAVE_FDS`         | 1     | 0                                          |
| `SCHED_HAVE_TLS`         | 1     | 0                                          |
| `SCHED_HAVE_SPINLOCK`    | 0     | 1                                          |
| `SCHED_HAVE_EVENTS`      | 0     | 1                                          |
| `SCHED_HAVE_ALARM`       | 0     | 1                                          |
| `SCHED_DYNAMIC_TASK`     | 1     | 0                                          |
| `SCHED_CLOCK_UPTIME`     | 0     | 1                                          |

All are `-D` overridable. Flags: fds is the POSIX poll layer; TLS is
per-thread state (off: per-core arrays); spin lock selects the lock
backend; events is the `__wfe()` idle; alarm is deadline wake-up; dynamic
task selects heap task list vs `SCHED_TASK_LIMIT` (default 16) static
table; uptime selects `time_us_64` vs wall clock.

rp2040 needs pico-sdk `hardware_sync` and `hardware_timer`. Both cores run
`sched_main()`; idle cores park in `__wfe()`, woken by `__sev()` or the one
claimed hardware alarm armed at the nearest deadline. The whole API is
interrupt-safe: `spin_lock_blocking` masks IRQs while held. Footprint,
`-Os` cortex-m0+: 1.3 KB text and 0.4 KB RAM for the core, 284 B text for
semaphores.

A runnable firmware lives in [examples/rp2040](examples/rp2040/): own
pico-sdk pull, cmake build, USB CDC AT shell, GPIO IRQ -> semaphore wake.

### Waking from PIO

PIO free-runs while cores sleep; its IRQ handler wakes a parked listener
through a semaphore:

```c
// pio asm: on sample complete, raise PIO0_IRQ_0
// irq set 0

static struct sched_sem rx_sem;

static void pio_irq_handler(void) {
  irq_set_enabled(PIO0_IRQ_0, false);
  sched_sem_signal(&rx_sem, 1);  // wakes waiters, SEVs idle cores
}

irq_set_exclusive_handler(PIO0_IRQ_0, pio_irq_handler);
irq_set_enabled(PIO0_IRQ_0, true);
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
- Static-table targets keep task handles permanently valid; slots are reused at allocation, not compaction.
- Idle waits are pluggable: `poll()` with fds, `__wfe()` plus hardware alarm without them.

## License

See [LICENSE.md](LICENSE.md). FGPL license.
