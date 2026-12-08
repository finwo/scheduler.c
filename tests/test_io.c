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

static void fdset_init(struct pollfd *pfds, int n, int fd) {
  for (int i = 0; i < n; i++) {
    pfds[i].fd      = fd;
    pfds[i].events  = POLLIN;
    pfds[i].revents = 0;
  }
}

void test_fdset_outside(void) {
  struct pollfd pfd;
  fdset_init(&pfd, 1, 0);
  CHECK(sched_fd_set_await(&pfd, 1, -1) == -1);
  CHECK(sched_fd_set_await(NULL, 1, -1) == -1);
  CHECK(sched_fd_set_await(&pfd, 0, -1) == -1);
  CHECK(sched_fd_set_await(&pfd, -1, -1) == -1);
}

static int g_fs_first[2];
static int g_fs_idle[2];
static int g_fs_hits;

static void fdset_first_task(void *udata) {
  (void)udata;
  struct pollfd pfds[2];
  fdset_init(pfds, 2, g_fs_first[0]);
  pfds[1].fd = g_fs_idle[0];
  int n      = sched_fd_set_await(pfds, 2, -1);
  CHECK(n == 1);
  CHECK(pfds[0].revents == POLLIN);
  CHECK(pfds[1].revents == 0);
  char c = 0;
  CHECK(read(g_fs_first[0], &c, 1) == 1);
  CHECK(c == 'A');
  g_fs_hits++;
}

static void fdset_first_writer(void *udata) {
  (void)udata;
  sched_delay(20);
  CHECK(write(g_fs_first[1], "A", 1) == 1);
}

void test_fdset_first(void) {
  CHECK(test_pipe(g_fs_first) == 0);
  CHECK(test_pipe(g_fs_idle) == 0);
  g_fs_hits = 0;
  sched_spawn(fdset_first_task, NULL);
  sched_spawn(fdset_first_writer, NULL);
  sched_main();
  CHECK(g_fs_hits == 1);
  close(g_fs_first[0]);
  close(g_fs_first[1]);
  close(g_fs_idle[0]);
  close(g_fs_idle[1]);
}

static int g_fs_a[2];
static int g_fs_b[2];
static int g_fs_both;

static void fdset_both_task(void *udata) {
  (void)udata;
  CHECK(write(g_fs_a[1], "A", 1) == 1);
  CHECK(write(g_fs_b[1], "B", 1) == 1);
  struct pollfd pfds[2];
  fdset_init(pfds, 2, g_fs_a[0]);
  pfds[1].fd = g_fs_b[0];
  int n      = sched_fd_set_await(pfds, 2, -1);
  CHECK(n == 2);
  CHECK((pfds[0].revents & POLLIN) != 0);
  CHECK((pfds[1].revents & POLLIN) != 0);
  g_fs_both = n;
}

void test_fdset_both(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  CHECK(test_pipe(g_fs_b) == 0);
  g_fs_both = 0;
  sched_spawn(fdset_both_task, NULL);
  sched_main();
  CHECK(g_fs_both == 2);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
  close(g_fs_b[0]);
  close(g_fs_b[1]);
}

static int     g_fs_timeout;
static int     g_fs_timeout_rev;
static int64_t g_fs_elapsed;
static int     g_fs_later_done;
static int     g_fs_later_at_return;

static void fdset_timeout_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  int64_t t0           = sched_now_ms();
  g_fs_timeout         = sched_fd_set_await(&pfd, 1, 150);
  g_fs_elapsed         = sched_now_ms() - t0;
  g_fs_timeout_rev     = pfd.revents;
  g_fs_later_at_return = g_fs_later_done;
}

static void fdset_later_task(void *udata) {
  (void)udata;
  sched_delay(500);
  g_fs_later_done = 1;
}

void test_fdset_timeout(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_timeout         = -1;
  g_fs_timeout_rev     = -1;
  g_fs_elapsed         = 0;
  g_fs_later_done      = 0;
  g_fs_later_at_return = -1;
  sched_spawn(fdset_later_task, NULL);
  sched_spawn(fdset_timeout_task, NULL);
  sched_main();
  CHECK(g_fs_timeout == 0);
  CHECK(g_fs_timeout_rev == 0);
  CHECK(g_fs_elapsed >= 140);
  CHECK(g_fs_elapsed < 350);
  CHECK(g_fs_later_at_return == 0);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
}

static int g_fs_zero;

static void fdset_zero_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  g_fs_zero = sched_fd_set_await(&pfd, 1, 0);
}

void test_fdset_zero(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_zero = -1;
  sched_spawn(fdset_zero_task, NULL);
  sched_main();
  CHECK(g_fs_zero == 0);

  CHECK(write(g_fs_a[1], "z", 1) == 1);
  g_fs_zero = -1;
  sched_spawn(fdset_zero_task, NULL);
  sched_main();
  CHECK(g_fs_zero == 1);

  char c = 0;
  CHECK(read(g_fs_a[0], &c, 1) == 1);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
}

static int g_fs_dup;
static int g_fs_dup_ref;

static void fdset_dup_task(void *udata) {
  (void)udata;
  CHECK(write(g_fs_a[1], "d", 1) == 1);
  struct pollfd ref[2];
  struct pollfd pfds[2];
  fdset_init(ref, 2, g_fs_a[0]);
  fdset_init(pfds, 2, g_fs_a[0]);
  g_fs_dup_ref = poll(ref, 2, 0);
  g_fs_dup     = sched_fd_set_await(pfds, 2, -1);
  for (int i = 0; i < 2; i++) {
    CHECK(pfds[i].revents == ref[i].revents);
  }
}

static int g_fs_shared_set;
static int g_fs_shared_fd;

static void fdset_shared_set_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  g_fs_shared_set = sched_fd_set_await(&pfd, 1, -1);
}

static void fdset_shared_fd_task(void *udata) {
  (void)udata;
  CHECK(sched_fd_await(g_fs_a[0], POLLIN) == 0);
  g_fs_shared_fd = 1;
}

static void fdset_shared_writer(void *udata) {
  (void)udata;
  sched_delay(20);
  CHECK(write(g_fs_a[1], "s", 1) == 1);
}

void test_fdset_dup(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_dup     = -1;
  g_fs_dup_ref = -1;
  sched_spawn(fdset_dup_task, NULL);
  sched_main();
  CHECK(g_fs_dup >= 1);
  CHECK(g_fs_dup == g_fs_dup_ref);
  close(g_fs_a[0]);
  close(g_fs_a[1]);

  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_shared_set = -1;
  g_fs_shared_fd  = 0;
  sched_spawn(fdset_shared_set_task, NULL);
  sched_spawn(fdset_shared_fd_task, NULL);
  sched_spawn(fdset_shared_writer, NULL);
  sched_main();
  CHECK(g_fs_shared_set == 1);
  CHECK(g_fs_shared_fd == 1);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
}

static int g_fs_hup_rev;

static void fdset_hup_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  CHECK(sched_fd_set_await(&pfd, 1, 2000) == 1);
  g_fs_hup_rev = pfd.revents;
}

static void fdset_hup_closer(void *udata) {
  (void)udata;
  sched_delay(20);
  close(g_fs_a[1]);
}

void test_fdset_hup(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_hup_rev = 0;
  sched_spawn(fdset_hup_task, NULL);
  sched_spawn(fdset_hup_closer, NULL);
  sched_main();
  CHECK((g_fs_hup_rev & POLLHUP) != 0);
  close(g_fs_a[0]);
}

static int g_fs_nval;
static int g_fs_nval_rev;

static void fdset_nval_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  g_fs_nval     = sched_fd_set_await(&pfd, 1, 2000);
  g_fs_nval_rev = pfd.revents;
}

static void fdset_nval_closer(void *udata) {
  (void)udata;
  sched_delay(20);
  close(g_fs_a[0]);
}

void test_fdset_nval(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_nval     = -1;
  g_fs_nval_rev = 0;
  sched_spawn(fdset_nval_task, NULL);
  sched_spawn(fdset_nval_closer, NULL);
  sched_main();
  CHECK(g_fs_nval == 1);
  CHECK((g_fs_nval_rev & POLLNVAL) != 0);
  close(g_fs_a[1]);
}

static int           g_fs_runs;
static sched_task_t *g_fs_victim;

static void fdset_victim_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  sched_fd_set_await(&pfd, 1, -1);
  g_fs_runs++;
}

static void fdset_killer_task(void *udata) {
  (void)udata;
  sched_delay(20);
  CHECK(sched_remove(g_fs_victim) == 0);
}

void test_fdset_killed(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  g_fs_runs   = 0;
  g_fs_victim = sched_spawn(fdset_victim_task, NULL);
  sched_spawn(fdset_killer_task, NULL);
  sched_main();
  CHECK(g_fs_runs == 0);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
}

static struct sched_sem g_fs_sem;
static sched_task_t     *g_fs_parker;
static int               g_fs_sem_ok;
static int64_t           g_fs_sem_elapsed;
static int               g_fs_parker_woke;

static void fdset_sem_task(void *udata) {
  (void)udata;
  int64_t t0 = sched_now_ms();
  CHECK(sched_sem_await(&g_fs_sem) == 0);
  g_fs_sem_elapsed = sched_now_ms() - t0;
  g_fs_sem_ok      = 1;
}

static void fdset_parker_task(void *udata) {
  (void)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_a[0]);
  sched_fd_set_await(&pfd, 1, -1);
  g_fs_parker_woke = 1;
}

static void fdset_signal_task(void *udata) {
  (void)udata;
  sched_delay(20);
  sched_sem_signal(&g_fs_sem, 1);
  CHECK(sched_remove(g_fs_parker) == 0);
}

void test_fdset_sem_wake(void) {
  CHECK(test_pipe(g_fs_a) == 0);
  sched_sem_init(&g_fs_sem, 0);
  g_fs_sem_ok      = 0;
  g_fs_sem_elapsed = 0;
  g_fs_parker_woke = 0;
  g_fs_parker      = sched_spawn(fdset_parker_task, NULL);
  sched_spawn(fdset_sem_task, NULL);
  sched_spawn(fdset_signal_task, NULL);
  sched_main();
  CHECK(g_fs_sem_ok == 1);
  CHECK(g_fs_sem_elapsed < 300);
  CHECK(g_fs_parker_woke == 0);
  close(g_fs_a[0]);
  close(g_fs_a[1]);
}

#define FDSET_GROW 20

static int g_fs_grow[FDSET_GROW][2];
static int g_fs_hold[2];

static void fdset_grow_task(void *udata) {
  int           i = (int)(intptr_t)udata;
  struct pollfd pfd;
  fdset_init(&pfd, 1, g_fs_grow[i][0]);
  CHECK(sched_fd_set_await(&pfd, 1, i ? -1 : 2000) == 1);
  if (i) return;
  for (int k = 1; k < FDSET_GROW; k++) CHECK(write(g_fs_grow[k][1], "g", 1) == 1);
  CHECK(write(g_fs_hold[1], "g", 1) == 1);
}

static void fdset_grow_writer(void *udata) {
  (void)udata;
  struct pollfd pfd;
  CHECK(write(g_fs_grow[0][1], "g", 1) == 1);
  fdset_init(&pfd, 1, g_fs_hold[0]);
  CHECK(sched_fd_set_await(&pfd, 1, -1) == 1);
}

void test_fdset_grow(void) {
  CHECK(test_pipe(g_fs_hold) == 0);
  for (int i = 0; i < FDSET_GROW; i++) CHECK(test_pipe(g_fs_grow[i]) == 0);
  for (int i = 0; i < FDSET_GROW; i++)
    sched_spawn(fdset_grow_task, (void *)(intptr_t)i);
  sched_spawn(fdset_grow_writer, NULL);
  sched_main();
  close(g_fs_hold[0]);
  close(g_fs_hold[1]);
  for (int i = 0; i < FDSET_GROW; i++) {
    close(g_fs_grow[i][0]);
    close(g_fs_grow[i][1]);
  }
}

#endif  // SCHED_HAVE_FDS
