CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -g -pthread -I../src
LDFLAGS ?=

SPINE = ../src/scheduler.c ../src/scheduler-context.S
DEPS  = $(SPINE) ../src/scheduler.h ../src/scheduler-internal.h ../src/scheduler-context.h

EXAMPLES = example_basic example_periodic example_io example_fdset example_removal example_multi example_sem example_threads

.PHONY: all clean

all: $(EXAMPLES)

example_basic: example_basic.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

example_periodic: example_periodic.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

example_io: example_io.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

example_fdset: example_fdset.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

example_removal: example_removal.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

example_multi: example_multi.c $(DEPS) ../src/sched-sem.c ../src/sched-sem.h
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) ../src/sched-sem.c $(LDFLAGS)

example_sem: example_sem.c $(DEPS) ../src/sched-sem.c ../src/sched-sem.h
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) ../src/sched-sem.c $(LDFLAGS)

example_threads: example_threads.c $(DEPS)
	$(CC) $(CFLAGS) -o $@ $< $(SPINE) $(LDFLAGS)

clean:
	rm -f $(EXAMPLES)
