#include "test.h"

#if SCHED_HAVE_FDS

static int g_watch_fd;
static int g_watch_runs;

static int io_watch(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_watch_runs++ == 0) {
    int fds[2] = {1, g_watch_fd};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  char c = 0;
  CHECK(read(g_watch_fd, &c, 1) == 1);
  CHECK(c == 'X');
  return SCHED_DONE;
}

void test_watch_outside(void) {
  int fds[1] = {0};
  CHECK(sched_watch(NULL) == -1);
  CHECK(sched_watch(fds) == -1);
}

void test_watch_pipe(void) {
  int p[2];
  CHECK(test_pipe(p) == 0);
  g_watch_fd   = p[0];
  g_watch_runs = 0;
  CHECK(write(p[1], "X", 1) == 1);
  sched_create(NULL, io_watch, NULL);
  CHECK(sched_main() == 0);
  CHECK(g_watch_runs == 2);
  close(p[0]);
  close(p[1]);
}

static int g_multi_a;
static int g_multi_b;
static int g_multi_runs;

static int io_multi(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_multi_runs++ == 0) {
    int fds[3] = {2, g_multi_a, g_multi_b};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  int a = test_wait_fd(g_multi_a, 0);
  int b = test_wait_fd(g_multi_b, 0);
  CHECK(a || b);
  if (a) {
    char c = 0;
    CHECK(read(g_multi_a, &c, 1) == 1);
  }
  if (b) {
    char c = 0;
    CHECK(read(g_multi_b, &c, 1) == 1);
  }
  return SCHED_DONE;
}

void test_watch_multi(void) {
  int pa[2];
  int pb[2];
  CHECK(test_pipe(pa) == 0);
  CHECK(test_pipe(pb) == 0);
  g_multi_a   = pa[0];
  g_multi_b   = pb[0];
  g_multi_runs = 0;
  CHECK(write(pb[1], "B", 1) == 1);
  sched_create(NULL, io_multi, NULL);
  sched_main();
  CHECK(g_multi_runs == 2);
  close(pa[0]);
  close(pa[1]);
  close(pb[0]);
  close(pb[1]);
}

static int g_neg_fd;
static int g_neg_runs;

static int io_negative(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_neg_runs++ == 0) {
    int fds[3] = {2, -1, g_neg_fd};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  char c = 0;
  CHECK(read(g_neg_fd, &c, 1) == 1);
  return SCHED_DONE;
}

void test_watch_negative(void) {
  int p[2];
  CHECK(test_pipe(p) == 0);
  g_neg_fd   = p[0];
  g_neg_runs = 0;
  CHECK(write(p[1], "N", 1) == 1);
  sched_create(NULL, io_negative, NULL);
  sched_main();
  CHECK(g_neg_runs == 2);
  close(p[0]);
  close(p[1]);
}

static int g_clear_fd;
static int g_clear_runs;

static int io_clear(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_clear_runs++;
  if (g_clear_runs == 1) {
    int fds[2] = {1, g_clear_fd};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  if (g_clear_runs == 2) {
    sched_watch(NULL);
    return SCHED_YIELD;
  }
  return SCHED_DONE;
}

void test_watch_clear(void) {
  int p[2];
  CHECK(test_pipe(p) == 0);
  g_clear_fd   = p[0];
  g_clear_runs = 0;
  CHECK(write(p[1], "C", 1) == 1);
  sched_create(NULL, io_clear, NULL);
  sched_main();
  CHECK(g_clear_runs == 3);
  close(p[0]);
  close(p[1]);
}

static int g_sh_a[2];
static int g_sh_b[2];
static int g_sh_c[2];
static int g_sh_runs;
static int g_sh_write_a;
static int g_sh_write_c;
static int64_t g_sh_t1;
static int64_t g_sh_elapsed;

static int io_shrink_watch(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_sh_runs++ == 0) {
    int fds[3] = {2, g_sh_a[0], g_sh_b[0]};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  if (g_sh_runs == 2) {
    int fds[2] = {1, g_sh_c[0]};
    g_sh_t1 = sched_now_ms();
    sched_watch(fds);
    return SCHED_YIELD;
  }
  g_sh_elapsed = sched_now_ms() - g_sh_t1;
  return SCHED_DONE;
}

static int io_shrink_write_a(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_sh_write_a++ == 0) return sched_sleep(100);
  CHECK(write(g_sh_a[1], "A", 1) == 1);
  return SCHED_DONE;
}

static int io_shrink_write_c(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_sh_write_c++ == 0) return sched_sleep(600);
  CHECK(write(g_sh_c[1], "C", 1) == 1);
  return SCHED_DONE;
}

// Dropping fd A from the watch set must stop waking on A. A stale entry in
// an implementation keeps the task subscribed and wakes it at ~100ms instead
// of ~600ms, when C is actually written.
void test_watch_shrink(void) {
  CHECK(test_pipe(g_sh_a) == 0);
  CHECK(test_pipe(g_sh_b) == 0);
  CHECK(test_pipe(g_sh_c) == 0);
  g_sh_runs    = 0;
  g_sh_write_a = 0;
  g_sh_write_c = 0;
  g_sh_t1      = 0;
  g_sh_elapsed = 0;
  CHECK(write(g_sh_b[1], "B", 1) == 1);

  sched_create(NULL, io_shrink_watch, NULL);
  sched_create(NULL, io_shrink_write_a, NULL);
  sched_create(NULL, io_shrink_write_c, NULL);
  sched_main();

  CHECK(g_sh_runs == 3);
  CHECK(g_sh_elapsed >= 300);
  close(g_sh_a[0]);
  close(g_sh_a[1]);
  close(g_sh_b[0]);
  close(g_sh_b[1]);
  close(g_sh_c[0]);
  close(g_sh_c[1]);
}

static int g_nval_fd;
static int g_nval_runs;
static int g_nval_close;

static int io_nval_watch(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_nval_runs++ == 0) {
    int fds[2] = {1, g_nval_fd};
    sched_watch(fds);
    return SCHED_YIELD;
  }
  return SCHED_DONE;
}

static int io_nval_close(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_nval_close++ == 0) return sched_sleep(50);
  close(g_nval_fd);
  return SCHED_DONE;
}

void test_watch_pollnval(void) {
  int p[2];
  CHECK(test_pipe(p) == 0);
  g_nval_fd    = p[0];
  g_nval_runs  = 0;
  g_nval_close = 0;
  sched_create(NULL, io_nval_watch, NULL);
  sched_create(NULL, io_nval_close, NULL);
  sched_main();
  CHECK(g_nval_runs == 2);
  close(p[1]);
}

#endif  // SCHED_HAVE_FDS
