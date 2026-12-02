CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -g -O1 -pthread -D_POSIX_C_SOURCE=200809L
LDFLAGS ?=

SRC = test_core.c test_timer.c test_io.c test_sem.c test_threads.c main.c
HDR = test.h

ALL = test test_st

.PHONY: all run clean

all: $(ALL)

test: $(SRC) $(HDR) ../src/scheduler.c ../src/scheduler-internal.h ../src/scheduler.h ../src/sched-sem.c ../src/sched-sem.h
	$(CC) $(CFLAGS) -I../src -o $@ $(SRC) ../src/scheduler.c ../src/sched-sem.c $(LDFLAGS)

test_st: $(SRC) $(HDR) ../src/scheduler.c ../src/scheduler-internal.h ../src/scheduler.h ../src/sched-sem.c ../src/sched-sem.h
	$(CC) $(CFLAGS) -DSCHED_NO_PTHREAD -I../src -o $@ $(SRC) ../src/scheduler.c ../src/sched-sem.c $(LDFLAGS)

run: $(ALL)
	@for t in $(ALL); do echo "== $$t"; ./$$t || exit 1; done

clean:
	rm -f $(ALL)
	rm -rf *.dSYM
