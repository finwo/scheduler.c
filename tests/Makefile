CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -g -O1 -pthread -D_POSIX_C_SOURCE=200809L
O2FLAGS ?= -std=c99 -Wall -Wextra -g -O2 -pthread -D_POSIX_C_SOURCE=200809L
SANFLAGS = $(CFLAGS) -fsanitize=undefined -fno-sanitize-recover=all
LDFLAGS ?=

SRC = test_core.c test_timer.c test_io.c test_sem.c test_threads.c main.c
HDR = test.h
LIB = ../src/scheduler.c ../src/sched-sem.c ../src/scheduler-context.S
DEP = $(SRC) $(HDR) $(LIB) ../src/scheduler-internal.h ../src/scheduler.h ../src/scheduler-context.h ../src/sched-sem.c ../src/sched-sem.h
MOCK = pico-mock/mock.c
MOCKDEP = $(MOCK) pico-mock/hardware/sync.h pico-mock/hardware/timer.h

ALL = test test_o2 test_st test_nofd test_mock

.PHONY: all run clean

all: $(ALL)

test: $(DEP)
	$(CC) $(CFLAGS) -I../src -o $@ $(SRC) $(LIB) $(LDFLAGS)

test_o2: $(DEP)
	$(CC) $(O2FLAGS) -I../src -o $@ $(SRC) $(LIB) $(LDFLAGS)

test_st: $(DEP)
	$(CC) $(CFLAGS) -DSCHED_NO_PTHREAD -I../src -o $@ $(SRC) $(LIB) $(LDFLAGS)

test_nofd: $(DEP)
	$(CC) $(CFLAGS) -DSCHED_NO_FDS -I../src -o $@ $(SRC) $(LIB) $(LDFLAGS)

test_ubsan: $(DEP)
	$(CC) $(SANFLAGS) -I../src -o $@ $(SRC) $(LIB) $(LDFLAGS)

test_mock: $(DEP) $(MOCKDEP)
	$(CC) $(CFLAGS) -DSCHED_RP2040 -DSCHED_HAVE_DEBUG=0 -DSCHED_HAVE_WATCHDOG=0 -DSCHED_STACK_SIZE_DEFAULT=65536 -Ipico-mock -I../src -o $@ $(SRC) $(MOCK) $(LIB) $(LDFLAGS)

run: $(ALL)
	@for t in $(ALL); do echo "== $$t"; ./$$t || exit 1; done

clean:
	rm -f $(ALL)
	rm -rf *.dSYM
