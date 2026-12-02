# Examples

Each file is a complete, compilable program demonstrating a specific aspect of the scheduler.

## Building

From the repository root:

```sh
make -C examples
```

Or compile a single example manually:

```sh
gcc -pthread -o greet examples/example_basic.c src/scheduler.c
```

The semaphore example additionally needs `src/sched-sem.c`. All examples
are self-contained and require only the scheduler sources and the C
standard library. `-pthread` is optional; without it the library builds as
a single-threaded event loop.

## Index

| File                                     | Description                                                   |
|------------------------------------------|---------------------------------------------------------------|
| [example_basic.c](example_basic.c)       | Minimal one-shot task, runs once and exits                    |
| [example_periodic.c](example_periodic.c) | Timed task using `sched_sleep`, prints every second           |
| [example_io.c](example_io.c)             | I/O monitoring on a pipe, parks on the read end               |
| [example_removal.c](example_removal.c)   | Parent task spawns a child, then removes it after a delay     |
| [example_multi.c](example_multi.c)       | Multiple tasks sharing a context, coordinated shutdown        |
| [example_sem.c](example_sem.c)           | Semaphore producer and consumer                               |
| [example_threads.c](example_threads.c)   | Four pthreads running the scheduler, tasks spread across them |

## Running

```sh
./example_basic      # Prints "Hello, world!" and exits immediately
./example_periodic   # Prints a timestamp every second, exits after 5s
./example_io         # Reads from a pipe and prints each line
./example_removal    # Parent spawns and later removes its child
./example_multi       # Reader and writer tasks share a buffer via udata
./example_sem        # Producer signals, consumer waits and consumes
./example_threads    # Jobs picked up across four worker threads
```
