#include "test.h"

static int g_runs;

static void core_once(void *udata) {
  (void)udata;
  g_runs++;
}

void test_create_null(void) {
  CHECK(sched_create(NULL, NULL) == NULL);
}

void test_run_once(void) {
  g_runs = 0;
  CHECK(sched_spawn(core_once, NULL) != NULL);
  CHECK(sched_main() == 0);
  CHECK(g_runs == 1);
}

static long g_udata_val;

static void core_udata(void *udata) {
  g_udata_val = (long)udata;
}

void test_udata(void) {
  g_udata_val = 0;
  sched_spawn(core_udata, (void *)1234);
  sched_main();
  CHECK(g_udata_val == 1234);
}

static char g_log[32];
static int  g_log_n;

static void log_ch(char c) {
  if (g_log_n < 31) g_log[g_log_n++] = c;
  g_log[g_log_n] = '\0';
}

static void rr_a(void *udata) {
  (void)udata;
  for (int i = 0; i < 3; i++) {
    log_ch('a');
    sched_cede();
  }
}

static void rr_b(void *udata) {
  (void)udata;
  for (int i = 0; i < 3; i++) {
    log_ch('b');
    sched_cede();
  }
}

void test_round_robin(void) {
  g_log_n = 0;
  g_log[0] = '\0';
  sched_spawn(rr_a, NULL);
  sched_spawn(rr_b, NULL);
  sched_main();
  CHECK(strcmp(g_log, "ababab") == 0);
}

static int g_cede_runs;

static void cede_task(void *udata) {
  (void)udata;
  for (int i = 0; i < 5; i++) {
    g_cede_runs++;
    sched_cede();
  }
}

void test_cede(void) {
  g_cede_runs = 0;
  sched_spawn(cede_task, NULL);
  sched_main();
  CHECK(g_cede_runs == 5);
}

static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

static void locals_task(void *udata) {
  (void)udata;
  volatile int a = 10;
  volatile int b = 32;
  int          f = fib(15);
  sched_delay(5);
  CHECK(a == 10);
  CHECK(b == 32);
  CHECK(f == 610);
}

void test_stack_locals(void) {
  sched_spawn(locals_task, NULL);
  sched_main();
}

static double g_sse_sum;

__attribute__((noinline)) static double sse_fold(const double *v) {
  return v[0] + v[1] + v[2] + v[3];
}

static void sse_task(void *udata) {
  (void)udata;
  double v[4];
  v[0] = 0.5;
  v[1] = 1.5;
  v[2] = 2.5;
  v[3] = 3.5;
  sched_cede();
  g_sse_sum = sse_fold(v);
  sched_cede();
  CHECK(g_sse_sum == 8.0);
}

void test_stack_sse(void) {
  g_sse_sum = 0.0;
  sched_spawn(sse_task, NULL);
  sched_main();
  CHECK(g_sse_sum == 8.0);
}

void test_remove_null(void) {
  CHECK(sched_remove(NULL) == 1);
}

void test_remove_before_run(void) {
  g_runs = 0;
  sched_task_t *task = sched_spawn(core_once, NULL);
  CHECK(task != NULL);
  CHECK(sched_remove(task) == 0);
  sched_main();
  CHECK(g_runs == 0);
}

static sched_task_t *g_self;

static void self_remove(void *udata) {
  (void)udata;
  g_runs++;
  sched_remove(g_self);
}

void test_remove_self(void) {
  g_runs = 0;
  g_self = sched_spawn(self_remove, NULL);
  sched_main();
  CHECK(g_runs == 1);
}

static sched_task_t *g_victim;

static void sleeper(void *udata) {
  (void)udata;
  for (;;) {
    sched_delay(1000);
    g_runs += 100;
  }
}

static void killer(void *udata) {
  (void)udata;
  sched_delay(20);
  CHECK(sched_remove(g_victim) == 0);
}

void test_remove_other(void) {
  g_runs = 0;
  g_victim = sched_spawn(sleeper, NULL);
  sched_spawn(killer, NULL);
  sched_main();
  CHECK(g_runs == 0);
}

static void child_fn(void *udata) {
  (void)udata;
  g_runs++;
}

static void parent_fn(void *udata) {
  (void)udata;
  sched_spawn(child_fn, NULL);
  sched_delay(20);
  g_runs += 10;
}

void test_spawn_child(void) {
  g_runs = 0;
  sched_spawn(parent_fn, NULL);
  sched_main();
  CHECK(g_runs == 11);
}

static sched_task_t *g_join_target;
static int           g_join_done;
static int64_t       g_join_elapsed;

static void join_target_fn(void *udata) {
  (void)udata;
  sched_delay(100);
  g_join_done = 1;
}

static void join_waiter_fn(void *udata) {
  (void)udata;
  int64_t t0 = sched_now_ms();
  CHECK(sched_join(g_join_target) == 0);
  g_join_elapsed = sched_now_ms() - t0;
  CHECK(g_join_done == 1);
}

void test_join_waits(void) {
  g_join_done    = 0;
  g_join_elapsed = 0;
  g_join_target  = sched_spawn(join_target_fn, NULL);
  sched_spawn(join_waiter_fn, NULL);
  sched_main();
  CHECK(g_join_elapsed >= 90);
}

static int g_joined;

static void join_waiter2_fn(void *udata) {
  (void)udata;
  CHECK(sched_join(g_join_target) == 0);
  g_joined++;
}

void test_join_two(void) {
  g_joined      = 0;
  g_join_target = sched_spawn(join_target_fn, NULL);
  sched_spawn(join_waiter2_fn, NULL);
  sched_spawn(join_waiter2_fn, NULL);
  sched_main();
  CHECK(g_joined == 2);
}

static sched_task_t *g_self_join;

static void self_join_fn(void *udata) {
  (void)udata;
  CHECK(sched_join(g_self_join) == -1);
}

void test_join_self(void) {
  g_self_join = sched_spawn(self_join_fn, NULL);
  sched_main();
}

static void join_remover_fn(void *udata) {
  (void)udata;
  sched_delay(50);
  CHECK(sched_remove(g_join_target) == 0);
}

void test_join_removed(void) {
  g_joined      = 0;
  g_join_target = sched_spawn(join_target_fn, NULL);
  sched_spawn(join_waiter2_fn, NULL);
  sched_spawn(join_remover_fn, NULL);
  sched_main();
  CHECK(g_joined == 1);
}

void test_join_outside(void) {
  g_join_target = sched_spawn(join_target_fn, NULL);
  CHECK(sched_join(g_join_target) == -1);
  sched_main();
}

static void quick_fn(void *udata) {
  (void)udata;
  g_runs++;
}

static void reuse_joiner_fn(void *udata) {
  (void)udata;
  for (int i = 0; i < 4; i++) {
    sched_task_t *task = sched_spawn(quick_fn, NULL);
    CHECK(task != NULL);
    CHECK(sched_join(task) == 0);
  }
}

void test_join_reuse(void) {
  g_runs = 0;
  sched_spawn(reuse_joiner_fn, NULL);
  sched_main();
  CHECK(g_runs == 4);
}

#if SCHED_DYNAMIC_TASK
#include "scheduler-internal.h"

static int arena_runs;

static void arena_sleeper(void *udata) {
  (void)udata;
  sched_delay(10);
  arena_runs++;
}

static void arena_idle(void *udata) {
  (void)udata;
}

void test_arena_grow(void) {
  enum { TASKS = SCHED_ARENA_BITS + SCHED_ARENA_BITS / 2 };
  CHECK(sched.narenas == 0);
  arena_runs = 0;
  for (int i = 0; i < TASKS; i++) CHECK(sched_spawn(arena_sleeper, NULL) != NULL);
  CHECK(sched.narenas == 2);
  CHECK(sched_main() == 0);
  CHECK(arena_runs == TASKS);
  CHECK(sched.narenas == 0);
  CHECK(sched.arenas == NULL);
}

void test_arena_reuse(void) {
  sched_task_t *tasks[SCHED_ARENA_BITS];
  for (int i = 0; i < SCHED_ARENA_BITS; i++) {
    tasks[i] = sched_spawn(arena_idle, NULL);
    CHECK(tasks[i] != NULL);
  }
  CHECK(sched.narenas == 1);
  for (int i = 0; i < SCHED_ARENA_BITS; i++) CHECK(sched_remove(tasks[i]) == 0);
  CHECK(sched.narenas == 1);
  CHECK(sched_spawn(arena_idle, NULL) == tasks[0]);
  CHECK(sched_main() == 0);
}

void test_arena_release(void) {
  enum { FULL = 2 * SCHED_ARENA_BITS, TASKS = FULL + 2 };
  sched_task_t *tasks[TASKS];
  for (int i = 0; i < TASKS; i++) {
    tasks[i] = sched_spawn(arena_idle, NULL);
    CHECK(tasks[i] != NULL);
  }
  CHECK(sched.narenas == 3);

  for (int i = FULL; i < TASKS; i++) CHECK(sched_remove(tasks[i]) == 0);
  CHECK(sched.narenas == 3);

  for (int i = SCHED_ARENA_BITS; i < FULL; i++) CHECK(sched_remove(tasks[i]) == 0);
  CHECK(sched.narenas == 2);

  for (int i = 0; i < SCHED_ARENA_BITS; i++) CHECK(sched_remove(tasks[i]) == 0);
  CHECK(sched.narenas == 1);

  CHECK(sched_spawn(arena_idle, NULL) != NULL);
  CHECK(sched.narenas == 1);
  CHECK(sched_main() == 0);
}
#endif
