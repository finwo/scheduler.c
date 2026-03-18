# Examples

Each file is a complete, compilable C program demonstrating a specific aspect of the scheduler.

## Building

From the repository root:

```sh
make -C examples
```

Or compile a single example manually:

```sh
gcc -o greet examples/example_basic.c src/scheduler.c
```

All examples are self-contained and require only `src/scheduler.h`, `src/scheduler.c`, and the C standard library.

## Index

| File | Description |
|------|-------------|
| [example_basic.c](example_basic.c) | Minimal one-shot task — runs once and exits |
| [example_periodic.c](example_periodic.c) | Periodic task using timestamps to run every second |
| [example_io.c](example_io.c) | I/O monitoring on a pipe; waits for data to be readable |
| [example_removal.c](example_removal.c) | Parent task spawns a child task, then removes it after a delay |
| [example_multi.c](example_multi.c) | Multiple tasks sharing a context; coordinated shutdown |

## Running

```sh
./example_basic      # Prints "Hello, world!" and exits immediately
./example_periodic   # Prints a timestamp every second, exits after 5s
./example_io         # Reads from a pipe and prints each line
./example_removal    # Prints tick counts from two tasks; parent kills child
./example_multi       # Reader and writer tasks share a buffer via udata
```
