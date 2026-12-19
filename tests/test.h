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
    fflush(stdout);                                        \
  } while (0)

static inline void test_sleep_ms(int ms) {
  struct timespec ts;
  ts.tv_sec  = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
}

#if SCHED_HAVE_FDS
static inline int test_pipe(int p[2]) { return pipe(p); }
#endif

void test_create_null(void);
void test_run_once(void);
void test_udata(void);
void test_round_robin(void);
void test_cede(void);
void test_stack_locals(void);
void test_stack_sse(void);
void test_stack_deep_ok(void);
#if !SCHED_HAVE_WFE
void test_stack_overflow(void);
#endif
void test_remove_null(void);
void test_remove_before_run(void);
void test_remove_self(void);
void test_remove_other(void);
void test_spawn_child(void);
void test_join_waits(void);
void test_join_two(void);
void test_join_self(void);
void test_join_removed(void);
void test_join_outside(void);
void test_join_reuse(void);

#if SCHED_DYNAMIC_TASK
void test_arena_grow(void);
void test_arena_reuse(void);
void test_arena_release(void);
#endif

void test_delay_elapsed(void);
void test_delay_zero(void);
void test_delay_negative(void);
void test_delay_order(void);
void test_delay_removed(void);

#if SCHED_HAVE_FDS
void test_fd_outside(void);
void test_fd_readable(void);
void test_fd_multi(void);
void test_fd_nval(void);

void test_fdset_outside(void);
void test_fdset_first(void);
void test_fdset_both(void);
void test_fdset_timeout(void);
void test_fdset_zero(void);
void test_fdset_dup(void);
void test_fdset_hup(void);
void test_fdset_nval(void);
void test_fdset_killed(void);
void test_fdset_sem_wake(void);
void test_fdset_grow(void);
#endif

void test_sem_value(void);
void test_sem_wait(void);
void test_sem_multi(void);

void test_threads_complete(void);
void test_threads_sem(void);
void test_threads_fd(void);
void test_threads_fdset(void);

#endif  // SCHED_TEST_H
