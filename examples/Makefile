CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -g -pthread -I$(shell pwd)/..
LDFLAGS ?=

EXAMPLES = example_basic example_periodic example_io example_removal example_multi example_sem example_threads

.PHONY: all clean

all: $(EXAMPLES)

example_basic: example_basic.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_periodic: example_periodic.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_io: example_io.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_removal: example_removal.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_multi: example_multi.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_sem: example_sem.c ../src/scheduler.c ../src/sched-sem.c ../src/scheduler.h ../src/scheduler-internal.h ../src/sched-sem.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c ../src/sched-sem.c $(LDFLAGS)

example_threads: example_threads.c ../src/scheduler.c ../src/scheduler.h ../src/scheduler-internal.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

clean:
	rm -f $(EXAMPLES)
