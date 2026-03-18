# scheduler — Minimal Event-Loop Scheduler in C

A lightweight, single-file event-loop scheduler for Unix-like systems. Uses `select(2)` for I/O multiplexing with a linked list of tasks invoked on every tick.

```c
#include "src/scheduler.h"
#include <stdio.h>
#include <stdlib.h>

static int greet(int64_t ts, pt_task_t *task) {
    (void)ts; (void)task;
    printf("Hello, world!\n");
    return SCHED_DONE;
}

int main(void) {
    sched_create(greet, NULL);
    sched_main();
    return 0;
}
```

Compile and run:
```sh
gcc -o greet examples/example_basic.c src/scheduler.c && ./greet
# Hello, world!
```

---

## Features

- **Minimal** — ~120 lines of C, single header + single source file
- **No dependencies** — only `<stdint.h>` and `<sys/select.h>`
- **I/O multiplexing** — built-in `select(2)` integration via `sched_has_data()`
- **Semaphores** — cooperative synchronization via `sched_sem_*()` primitives
- **Cross-project friendly** — zero-configuration include via `config.mk`
- **Extensible** — task `udata` lets you attach arbitrary state

---

## Installation

### With dep (recommended)

```sh
dep add finwo/scheduler
```

### As a git submodule

```sh
git submodule add https://github.com/finwo/scheduler.c.git scheduler
```

Then in your `Makefile`, include `scheduler/config.mk`:
```make
include scheduler/config.mk
```

And add the include path:
```make
CFLAGS += -I$(shell pwd)/scheduler
```

### Manual

Copy `src/scheduler.h` and `src/scheduler.c` into your project.

---

## API Reference

### Status Codes

| Macro | Value | Meaning |
|-------|-------|---------|
| `SCHED_RUNNING` | 0 | Task wants to keep running; scheduler will call it again next tick |
| `SCHED_DONE` | 1 | Task has finished; scheduler removes it from the list |
| `SCHED_ERROR` | 2 | Task encountered an error; scheduler removes it |

### Task Callback

```c
typedef int (*pt_task_fn)(int64_t timestamp, pt_task_t *task);
```

Every task is a function of this type. It receives:

- `timestamp` — current time in **milliseconds since epoch**
- `task` — the task handle; use `task->udata` to access your attached data

Return one of `SCHED_RUNNING`, `SCHED_DONE`, or `SCHED_ERROR`.

### Task Handle

```c
typedef struct pt_task {
    struct pt_task *next;
    pt_task_fn      func;
    void           *udata;
    char            is_active;
    int             maxfd;
} pt_task_t;
```

The struct is opaque — create tasks via `sched_create()` and manage them through the public API.

### `sched_create`

```c
pt_task_t *sched_create(pt_task_fn fn, void *udata);
```

Register a new task. The task is prepended to the internal linked list, so it runs **before** any existing tasks on every tick (LIFO order).

- `fn` — your task callback; must not be `NULL`
- `udata` — arbitrary pointer passed to every callback invocation
- **Returns** — the new `pt_task_t*`, or `NULL` if `fn` is `NULL`

> [!TIP]
> Storing the returned `pt_task_t*` lets you remove the task later from any context — including from a different task or signal handler.

### `sched_remove`

```c
int sched_remove(pt_task_t *task);
```

Synchronously remove a task from the scheduler and free its memory.

- `task` — handle returned by `sched_create`; `NULL` is a no-op
- **Returns** — `0` on success, `1` if `task` was not found

> [!WARNING]
> Removing a task from within its own callback is safe — the scheduler saves the `next` pointer before invoking the callback.

### `sched_main`

```c
int sched_main(void);
```

Start the main event loop. Blocks until all tasks have been removed (each returned `SCHED_DONE` or `SCHED_ERROR`).

- **Returns** — `0` on normal exit (all tasks completed), or immediately `0` if the task list is empty on entry

### `sched_has_data`

```c
int sched_has_data(int *in_fds);
```

Check which file descriptors are ready for I/O. Call this from within a task callback. The array format is `[count, fd1, fd2, ..., fdN]`, where negative file descriptors are silently skipped.

**Phase 1 — register interest:** before `select()` fires, pass your FDs to register read interest.

```c
int fds[3] = { 2, sock_fd, pipe_fd };
int ready = sched_has_data(fds);  // registers sock_fd and pipe_fd
```

**Phase 2 — check result:** after `select()` returns, call again to get the first ready FD.

```c
int ready = sched_has_data(fds);  // returns first ready FD, or -1 if none
```

- **Returns** — the first ready FD from the array, or `-1` if none are ready

### Semaphores

Semaphores provide a lightweight synchronization primitive for coordinating tasks. The `value` field can represent signal counts, available bytes, or any resource count you choose.

```c
#include "src/sched-sem.h"

struct sched_sem {
    int value;
};
```

> [!NOTE]
> Semaphores are allocated by the user on the stack or heap. The scheduler does not manage their lifetime.

### `sched_sem_init`

```c
void sched_sem_init(struct sched_sem *sem, int amount);
```

Set the semaphore to an initial value.

```c
struct sched_sem mysem;
sched_sem_init(&mysem, 5);  // Start with 5 available
```

### `sched_sem_signal`

```c
void sched_sem_signal(struct sched_sem *sem, int amount);
```

Increment the semaphore by `amount`. Use to produce resources or signal events.

```c
sched_sem_signal(&mysem, 1);  // Add 1 to the count
```

### `sched_sem_consume`

```c
void sched_sem_consume(struct sched_sem *sem, int amount);
```

Decrement the semaphore by `amount`. Use to consume resources.

```c
sched_sem_consume(&mysem, 1);  // Take 1 from the count
```

### `sched_sem_wait`

```c
#define sched_sem_wait(sem) ...
```

A macro that blocks the current task if the semaphore is `<= 0`. If `value > 0`, the macro falls through and the task continues. If `value <= 0`, it returns `SCHED_RUNNING` to defer to the next tick.

```c
static int worker(int64_t ts, pt_task_t *task) {
    MyCtx *ctx = task->udata;

    sched_sem_wait(&ctx->sem);  // Wait for availability
    // If we get here, sem.value > 0

    sched_sem_consume(&ctx->sem, 1);  // Consume one unit
    // ... do work ...

    return SCHED_RUNNING;
}
```

---

## Usage Examples

Each example is a complete, compilable program.

| Example | Demonstrates |
|---------|-------------|
| [example_basic.c](examples/example_basic.c) | Minimal one-shot task |
| [example_periodic.c](examples/example_periodic.c) | Timer-based periodic task |
| [example_io.c](examples/example_io.c) | I/O monitoring with `sched_has_data()` |
| [example_removal.c](examples/example_removal.c) | Parent removes child task via returned `pt_task_t*` |
| [example_multi.c](examples/example_multi.c) | Multiple coordinated tasks sharing state |
| [example_sem.c](examples/example_sem.c) | Semaphore-based producer/consumer coordination |

See [examples/README.md](examples/README.md) for build instructions.

---

## Architecture

### Event Loop

`sched_main()` runs an infinite `for(;;)` loop:

1. Scan `g_want_fds` to find the highest file descriptor
2. Call `select()` with a **100 ms timeout** on that fd set
3. Record the `select()` result in `g_select_result`; clear `g_want_fds`
4. Call `gettimeofday()` and compute a millisecond timestamp
5. Iterate the task list; invoke each task callback with the timestamp
6. If a callback returns anything other than `SCHED_RUNNING`, remove the task
7. Exit when the task list is empty

### Task List

Tasks are stored in a singly-linked list. New tasks are **prepended** to the front (LIFO), meaning the most recently registered task runs first on each tick. This is a deliberate trade-off: O(1) insertion at the cost of insertion-order unpredictability.

### I/O Model

The scheduler uses `select(2)` rather than `poll(2)` or `epoll(7)`. This keeps the library dependency-free and portable across all Unix systems, but carries the standard `select(2)` limitations (see [Limitations](#limitations)).

---

## Memory Management

| Who allocates | Who frees | Notes |
|---|---|---|
| `sched_create()` → `udata` pointer | **Caller** | The scheduler never touches your `udata`. You must `free()` it yourself, typically in a cleanup task or after `sched_main()` returns. |
| `sched_create()` → `pt_task_t` struct | **`sched_remove()`** | Freed automatically when the task returns `SCHED_DONE` or `SCHED_ERROR`, or when explicitly removed. |
| `sched_sem` struct | **Caller** | Semaphores are allocated by the user. The scheduler does not manage their lifetime. |

**Pattern for owned `udata`:**

```c
static int cleanup_task(int64_t ts, pt_task_t *task) {
    MyCtx *ctx = task->udata;
    free(ctx->buf);
    free(ctx);
    return SCHED_DONE;
}
```

---

## Signal Handling

`sed_main()` calls `select(2)`, which is **not async-signal-safe** by itself. A few considerations:

### `select()` interruption

If a signal arrives while `select()` is blocked, it returns `-1` with `errno == EINTR`. The scheduler currently **ignores** this error — it loops and retries. This means signals cause a ~100 ms delay in worst case (the timeout), which is usually fine.

### Calling `sched_remove()` from a signal handler

This is **unsafe** — `sched_remove()` calls `free()` and modifies linked-list pointers, which are not async-signal-safe operations. If you need to stop tasks from signal handlers, use a volatile flag:

```c
static volatile sig_atomic_t keep_running = 1;

static int worker(int64_t ts, pt_task_t *task) {
    if (!keep_running) return SCHED_DONE;
    // ... do work
    return SCHED_RUNNING;
}
```

Then set `keep_running = 0` from the signal handler (this is safe because `sig_atomic_t` guarantees atomic read/write).

### `SA_RESTART`

If you install signal handlers with `sigaction()`, consider `SA_RESTART`. This restarts `select(2)` automatically rather than returning `-1/EINTR`, which avoids the spurious loop iteration. The scheduler tolerates both modes.

---

## Limitations

- **Not thread-safe.** All state lives in global/static variables. Use from a single thread, or wrap all calls in a mutex.
- **`select(2)` constraint.** File descriptors are limited to `[0, FD_SETSIZE)` (typically 1024). For higher fd counts, `poll(2)` or `epoll(7)` would be needed.
- **100 ms tick resolution.** The `select()` timeout is hardcoded to 100 ms. Tasks cannot run more frequently than this.
- **LIFO ordering.** New tasks are prepended, not appended. Execution order on each tick is newest-first.
- **No priorities.** All tasks are equal; there is no scheduling priority or weighting.
- **No recurring tasks built-in.** Tasks must explicitly return `SCHED_RUNNING` to be called again.

---

## License

See [LICENSE.md](LICENSE.md). ISC-style license — free to use, copy, modify, and distribute with attribution.
