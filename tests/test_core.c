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
