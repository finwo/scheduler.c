# scheduler

A lightweight cooperative event-loop scheduler. Thread-safe, I/O multiplexing, basic timers included

```c
#include "src/scheduler.h"
#include <stdio.h>

static void greet(void *udata) {
  (void)udata;
  printf("Hello, world!\n");
}

int main(void) {
  sched_init();
  sched_spawn(greet, NULL);
  return sched_main();
}
```

```sh
gcc -o greet examples/example_basic.c src/scheduler.c src/scheduler-context.S
./greet
```

## Features

- Stackful cooperative tasks: straight-line code with blocking calls
- Switch only at `sched_delay`, `sched_fd_await`, `sched_fd_set_await`, `sched_sem_await` or `sched_cede`
- Any number of threads or cores run `sched_main`
- Optional semaphores
- Scales down to the rp2040: spin lock, `__wfe` idle, hardware alarm timers
- C99 plus one assembler file, no other dependencies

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

Copy `src/scheduler.c`, `src/scheduler.h`, `src/scheduler-internal.h`,
`src/scheduler-context.h` and `src/scheduler-context.S` into your project.
Add `src/sched-sem.c` and `src/sched-sem.h` only if you use semaphores.

## Building

C99. POSIX builds use `poll(2)` and TLS. `-pthread` enables multithreading;
`-DSCHED_NO_PTHREAD` forces it off; `-DSCHED_NO_FDS` drops the fd layer.
rp2040 auto-detects via `PICO_ON_DEVICE` or forces with `-DSCHED_RP2040`;
there `sched_init()` must run first. See [Targets](#targets).

Unused parts such as `sched_join` or `sched_fd_await` cost nothing when the
toolchain can drop them: build with `-ffunction-sections -fdata-sections
-Wl,--gc-sections` on ELF or `-Wl,-dead_strip` on macOS. The pico-sdk build
already does this.

## API Reference

### `sched_init`

```c
void sched_init(void);
```

One-time setup: claims the lock, alarm and platform resources. Idempotent.
No-op on POSIX.

### Tasks

```c
typedef void (*sched_task_fn)(void *udata);

struct sched_opts {
  size_t stack_size;  // 0 = SCHED_STACK_SIZE_DEFAULT
  void  *udata;
};

sched_task_t *sched_create(sched_task_fn entry, const struct sched_opts *opts);
sched_task_t *sched_spawn(sched_task_fn entry, void *udata);
```

A task is a stack and an entry point. `entry(udata)` runs until it awaits or
returns. `sched_spawn` uses the default stack size. Stacks are allocated by
the scheduler and freed when the task exits. Returns NULL when the task
table or the stack allocation is exhausted.

| Flag                        | Default small | Default POSIX |
|-----------------------------|---------------|---------------|
| `SCHED_STACK_SIZE_DEFAULT`  | 256           | 32768         |
| `SCHED_TASK_LIMIT`          | 16            | 64            |

### `sched_remove`

```c
int sched_remove(sched_task_t *task);
```

Remove a task. Safe from any task and any thread. A waiting or runnable task
is freed immediately; a running one is killed at its next await. Returns 1 if
it was already gone. The handle is invalid afterwards.

### `sched_join`

```c
int sched_join(sched_task_t *task);
```

Park until the task has finished. Returns 0 on success, -1 for an invalid
handle, a self-join or when called outside a task. The handle stays valid
while a join is pending; once the target has exited and every joiner has
returned, it is gone.

### `sched_main`

```c
int sched_main(void);
```

Run tasks on this thread or core. Returns when no task is live.

### `sched_cede`

```c
void sched_cede(void);
```

Give up the core but stay runnable. The task is picked again in round-robin
order.

### `sched_delay`

```c
int sched_delay(int64_t ms);
```

Park the task for at least `ms` milliseconds. When no task is runnable the
scheduler sleeps until the nearest deadline: `poll()` timeout on POSIX, alarm
plus `__wfe` on rp2040.

### `sched_fd_set_await`

```c
int sched_fd_set_await(struct pollfd *pfds, int n, int timeout_ms);
```

Available when `SCHED_HAVE_FDS` is enabled. Park until any member of the set has
revents or the deadline passes. Revents are written for every member. Returns
the number of members with nonzero revents, 0 when only the deadline passed, and
-1 outside a task or for a bad set. `timeout_ms` is relative: `-1` waits without
a deadline, `0` scans once. The set lives on the caller's stack while it is
parked, and one idle thread at a time polls it, so all waiting sets still batch
into one `poll()`.

### `sched_fd_await`

```c
int sched_fd_await(int fd, short events);
```

Available when `SCHED_HAVE_FDS` is enabled. One-member shorthand for
`sched_fd_set_await`. Park until `fd` has any of the poll events.

### `sched_now_ms`

```c
int64_t sched_now_ms(void);
```

Milliseconds since epoch on POSIX, since boot on targets without a clock.

## Semaphores

A bolt-on in `src/sched-sem.c`.

```c
#include "src/sched-sem.h"

struct sched_sem sem;
sched_sem_init(&sem, 0);
```

| Function                         | Meaning                                          |
|----------------------------------|--------------------------------------------------|
| `sched_sem_signal(sem, amount)`  | Add units, wake waiters                          |
| `sched_sem_await(sem)`           | Take one unit, parking while the value is zero   |

No waiter list is kept: parked tasks poll the value, so `struct sched_sem` is
a single int and signaling is safe from interrupt context.

## Targets

`scheduler.h` derives feature flags from the detected platform; the code
branches on the flags only. `scheduler-context.S` has one switch backend per
architecture family and is selected by the compiler's own defines.

| Flag                     | POSIX | rp2040                                     |
|--------------------------|-------|--------------------------------------------|
| `SCHED_HAVE_FDS`         | 1     | 0                                          |
| `SCHED_HAVE_TLS`         | 1     | 0                                          |
| `SCHED_HAVE_SPINLOCK`    | 0     | 1                                          |
| `SCHED_HAVE_WFE`         | 0     | 1                                          |
| `SCHED_HAVE_DEBUG`       | 0     | 1                                          |
| `SCHED_HAVE_WATCHDOG`    | 0     | 1                                          |
| `SCHED_HAVE_ALARM`       | 0     | 1                                          |
| `SCHED_HAVE_NANOSLEEP`   | 1     | 0                                          |
| `SCHED_CLOCK_UPTIME`     | 0     | 1                                          |
| `SCHED_DYNAMIC_TASK`     | 1     | 0                                          |

All are `-D` overridable. Exactly one idle wait is derived from them, in this
order: `poll()`, `__wfe`, a condvar, `nanosleep`.

Context switch backends: armv6-m (`cortex-m0+`), arm, arm64, x86, amd64,
riscv32 and riscv64. Tested on rp2040 hardware, macOS arm64 and Linux
x86_64/arm64; the remaining backends are assembled but not run-tested. wasm
is not supported until stack switching lands in the platform; the
cooperative model needs a real stack per task.

rp2040 needs pico-sdk `hardware_sync` and `hardware_timer`. Both cores run
`sched_main()`; idle cores park in `__wfe()`, woken by `__sev()` or the one
claimed hardware alarm armed at the nearest deadline. All public calls are
interrupt-safe: `spin_lock_blocking` masks IRQs while held. Footprint at
`-Os` cortex-m0+ is about 2.0 KB of code and 0.7 KB of static RAM; each task
adds its stack (256 B default, more if it calls `printf`).

A runnable firmware lives in [examples/rp2040](examples/rp2040/): own
pico-sdk pull, cmake build, USB CDC AT shell, GPIO IRQ -> semaphore wake.

### Waking from PIO

PIO free-runs while cores sleep; its IRQ handler wakes a parked task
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
| [example_periodic.c](examples/example_periodic.c) | Timed task with `sched_delay`          |
| [example_io.c](examples/example_io.c)             | I/O wait on a pipe                     |
| [example_fdset.c](examples/example_fdset.c)       | Multi-fd wait with a deadline          |
| [example_removal.c](examples/example_removal.c)   | A task spawning and removing its child |
| [example_multi.c](examples/example_multi.c)       | Two tasks sharing state via `udata`    |
| [example_sem.c](examples/example_sem.c)           | Semaphore producer and consumer        |
| [example_threads.c](examples/example_threads.c)   | Four system threads picking up tasks   |

Build with `make -C examples`.

## Architecture

- Each task owns a stack; its whole state while suspended is the stack
  pointer and callee-saved registers on that stack.
- `sched_ctx_swap` saves the current context and resumes another; the first
  frame starts a trampoline that calls the entry function.
- A waiting task holds `struct sched_wait`: a checker function plus a union
  of context, absolute deadline or a borrowed fd set. The scheduler polls
  checkers under the lock; sentinels below `SCHED_WAIT_BORDER` mark the
  builtin deadline and fd waits.
- Idle cores sleep until the nearest deadline or the next fd or IRQ event.
- Tasks live in a fixed table on rp2040 and in 64-slot arenas when
  `SCHED_DYNAMIC_TASK` is enabled.
- Poll sets and joins hold a reference on their target, so removal or exit
  cannot free a task struct, or reuse its table slot, while someone still
  waits on it.

## License

See [LICENSE.md](LICENSE.md). FGPL license.
