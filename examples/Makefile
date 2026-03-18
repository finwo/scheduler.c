CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -g -I$(shell pwd)/..
LDFLAGS ?=

EXAMPLES = example_basic example_periodic example_io example_removal example_multi

.PHONY: all clean

all: $(EXAMPLES)

example_basic: example_basic.c ../src/scheduler.c ../src/scheduler.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_periodic: example_periodic.c ../src/scheduler.c ../src/scheduler.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_io: example_io.c ../src/scheduler.c ../src/scheduler.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_removal: example_removal.c ../src/scheduler.c ../src/scheduler.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

example_multi: example_multi.c ../src/scheduler.c ../src/scheduler.h
	$(CC) $(CFLAGS) -o $@ $< ../src/scheduler.c $(LDFLAGS)

clean:
	rm -f $(EXAMPLES)
