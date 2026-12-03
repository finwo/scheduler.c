#include "test.h"

#if SCHED_HAVE_FDS

static int g_pipe[2];

void test_fd_outside(void) {
  CHECK(sched_fd_await(0, POLLIN) == -1);
}

static void reader_task(void *udata) {
  (void)udata;
  CHECK(sched_fd_await(g_pipe[0], POLLIN) == 0);
  char c = 0;
  CHECK(read(g_pipe[0], &c, 1) == 1);
  CHECK(c == 'X');
}

static void writer_task(void *udata) {
  (void)udata;
  sched_delay(50);
  CHECK(write(g_pipe[1], "X", 1) == 1);
}

void test_fd_readable(void) {
  CHECK(test_pipe(g_pipe) == 0);
  sched_spawn(reader_task, NULL);
  sched_spawn(writer_task, NULL);
  sched_main();
  close(g_pipe[0]);
  close(g_pipe[1]);
}

static int g_pa[2];
static int g_pb[2];
static int g_hits;

static void read_a(void *udata) {
  (void)udata;
  CHECK(sched_fd_await(g_pa[0], POLLIN) == 0);
  char c = 0;
  CHECK(read(g_pa[0], &c, 1) == 1);
  g_hits++;
}

static void read_b(void *udata) {
  (void)udata;
  CHECK(sched_fd_await(g_pb[0], POLLIN) == 0);
  char c = 0;
  CHECK(read(g_pb[0], &c, 1) == 1);
  g_hits++;
}

static void write_both(void *udata) {
  (void)udata;
  sched_delay(50);
  CHECK(write(g_pa[1], "A", 1) == 1);
  CHECK(write(g_pb[1], "B", 1) == 1);
}

void test_fd_multi(void) {
  CHECK(test_pipe(g_pa) == 0);
  CHECK(test_pipe(g_pb) == 0);
  g_hits = 0;
  sched_spawn(read_a, NULL);
  sched_spawn(read_b, NULL);
  sched_spawn(write_both, NULL);
  sched_main();
  CHECK(g_hits == 2);
  close(g_pa[0]);
  close(g_pa[1]);
  close(g_pb[0]);
  close(g_pb[1]);
}

static int g_nval[2];
static int g_nval_woke;

static void nval_reader(void *udata) {
  (void)udata;
  CHECK(sched_fd_await(g_nval[0], POLLIN) == 0);
  g_nval_woke = 1;
}

static void nval_closer(void *udata) {
  (void)udata;
  sched_delay(50);
  close(g_nval[0]);
}

void test_fd_nval(void) {
  CHECK(test_pipe(g_nval) == 0);
  g_nval_woke = 0;
  sched_spawn(nval_reader, NULL);
  sched_spawn(nval_closer, NULL);
  sched_main();
  CHECK(g_nval_woke == 1);
  close(g_nval[1]);
}

#endif  // SCHED_HAVE_FDS
