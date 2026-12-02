#ifndef SCHED_TEST_H
#define SCHED_TEST_H

#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "sched-sem.h"
#include "scheduler.h"

extern int test_failures;
extern int test_checks;

#define CHECK(cond)                                                    \
  do {                                                                 \
    test_checks++;                                                     \
    if (!(cond)) {                                                     \
      fflush(stdout);                                                  \
      fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, \
              #cond);                                                  \
      test_failures++;                                                 \
    }                                                                  \
  } while (0)

#define RUN(fn)                                            \
  do {                                                     \
    int before = test_failures;                            \
    fn();                                                  \
    printf("%-28s %s\n", #fn,                              \
           test_failures == before ? "ok" : "FAIL");       \
  } while (0)

static inline void test_sleep_ms(int ms) {
  struct timespec ts;
  ts.tv_sec  = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
}

static inline int test_wait_fd(int fd, int ms) {
  struct pollfd p;
  p.fd      = fd;
  p.events  = POLLIN;
  p.revents = 0;
  return poll(&p, 1, ms) > 0;
}

static inline int test_pipe(int p[2]) { return pipe(p); }

void test_create_null(void);
void test_run_once(void);
void test_yield(void);
void test_error(void);
void test_udata(void);
void test_timestamp(void);
void test_round_robin(void);
void test_remove_null(void);
void test_remove_before_run(void);
void test_remove_self(void);
void test_remove_other(void);
void test_remove_twice(void);
void test_reuse(void);
void test_spawn_child(void);

void test_sleep_zero(void);
void test_sleep_elapsed(void);
void test_sleep_negative(void);
void test_sleep_order(void);
void test_sleep_removed(void);

#if SCHED_HAVE_FDS
void test_watch_outside(void);
void test_watch_pipe(void);
void test_watch_multi(void);
void test_watch_negative(void);
void test_watch_clear(void);
void test_watch_shrink(void);
void test_watch_pollnval(void);
#endif

void test_sem_value(void);
void test_sem_wait(void);
void test_sem_multi(void);

void test_threads_complete(void);
void test_threads_sem(void);
void test_threads_fd(void);

#endif  // SCHED_TEST_H
