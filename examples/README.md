# Examples

Each file is a complete, compilable program demonstrating a specific aspect of the scheduler.

## Building

From the repository root:

```sh
make -C examples
```

Or compile a single example manually:

```sh
gcc -pthread -o greet examples/example_basic.c src/scheduler.c src/scheduler-context.S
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
| [rp2040/](rp2040/)                       | Bare-metal rp2040 firmware, own pico-sdk, AT shell over USB   |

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

## rp2040

`rp2040/` is a bare-metal firmware for the static-table target. It pulls its
own pico-sdk, builds with cmake, and talks over USB CDC.

```sh
cd rp2040
./build.sh
./flash.sh
```

`build.sh` clones `pico-sdk/` on first run. `flash.sh` reflashes over USB: it
sends `AT+BOOTSEL` to the running firmware, waits for the RPI-RP2 volume and
copies the UF2. Works on macOS and Linux.

Both cores run `sched_main()`. Tasks: an AT shell, a 1 s `tick`, a listener
parked on a semaphore signalled by the HCS300 PWM interrupt on GPIO13, and a
task pulsing S0 (GPIO14) high for 10 ms every 3 s to trigger a transmission.
The HCS300 completes its packet after release, so one short pulse is one
transmission. Tasks that call `printf` use 2 KB stacks.

| Command      | Meaning                       |
|--------------|-------------------------------|
| `AT`         | Prints `OK`                   |
| `AT+RX`      | Prints the PWM edge count     |
| `AT+RST`     | Reboots                       |
| `AT+BOOTSEL` | Enters BOOTSEL for reflashing |
