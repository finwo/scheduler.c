#include "test.h"

static int g_runs;

static int core_once(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_runs++;
  return SCHED_DONE;
}

void test_create_null(void) { CHECK(sched_create(NULL, NULL, NULL) == NULL); }

void test_run_once(void) {
  g_runs = 0;
  CHECK(sched_create(NULL, core_once, NULL) != NULL);
  CHECK(sched_main() == 0);
  CHECK(g_runs == 1);
}

static int g_yields;

static int core_yield(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_yields++;
  return g_yields < 3 ? SCHED_YIELD : SCHED_DONE;
}

void test_yield(void) {
  g_yields = 0;
  sched_create(NULL, core_yield, NULL);
  sched_main();
  CHECK(g_yields == 3);
}

static int g_errors;

static int core_error(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_errors++;
  return SCHED_ERROR;
}

void test_error(void) {
  g_errors = 0;
  sched_create(NULL, core_error, NULL);
  sched_main();
  CHECK(g_errors == 1);
}

static void *g_udata;

static int core_udata(int64_t ts, sched_task_t *task) {
  (void)ts;
  CHECK(task->udata == g_udata);
  return SCHED_DONE;
}

void test_udata(void) {
  int marker = 1;
  g_udata    = &marker;
  sched_create(NULL, core_udata, g_udata);
  sched_main();
}

static int64_t g_ts;

static int core_ts(int64_t ts, sched_task_t *task) {
  (void)task;
  g_ts = ts;
  return SCHED_DONE;
}

void test_timestamp(void) {
  int64_t before = sched_now_ms();
  g_ts           = 0;
  sched_create(NULL, core_ts, NULL);
  sched_main();
  int64_t after = sched_now_ms();
  CHECK(g_ts >= before && g_ts <= after);

  int64_t a = sched_now_ms();
  test_sleep_ms(20);
  int64_t b = sched_now_ms();
  CHECK(b >= a + 10);
}

static int g_order[16];
static int g_order_n;
static int g_rr_runs[3];

static int core_rr(int64_t ts, sched_task_t *task) {
  (void)ts;
  int id           = (int)(intptr_t)task->udata;
  g_order[g_order_n++] = id;
  if (++g_rr_runs[id] == 1) return SCHED_YIELD;
  return SCHED_DONE;
}

void test_round_robin(void) {
  g_order_n = 0;
  memset(g_rr_runs, 0, sizeof(g_rr_runs));
  for (int i = 0; i < 3; i++) sched_create(NULL, core_rr, (void *)(intptr_t)i);
  sched_main();
  CHECK(g_order_n == 6);
  for (int i = 0; i < 6 && i < g_order_n; i++) CHECK(g_order[i] == i % 3);
}

void test_remove_null(void) { CHECK(sched_remove(NULL) == 1); }

static int g_removed_runs;

static int core_never(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_removed_runs++;
  return SCHED_DONE;
}

void test_remove_before_run(void) {
  g_removed_runs = 0;
  sched_task_t *task = sched_create(NULL, core_never, NULL);
  CHECK(task != NULL);
  CHECK(sched_remove(task) == 0);
  CHECK(sched_remove(task) == 1);
  sched_main();
  CHECK(g_removed_runs == 0);
}

static int g_self_runs;

static int core_self(int64_t ts, sched_task_t *task) {
  (void)ts;
  g_self_runs++;
  CHECK(sched_remove(task) == 0);
  return SCHED_DONE;
}

void test_remove_self(void) {
  g_self_runs = 0;
  sched_create(NULL, core_self, NULL);
  sched_main();
  CHECK(g_self_runs == 1);
}

static sched_task_t *g_victim;
static int        g_victim_runs;

static int core_victim(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_victim_runs++;
  return SCHED_DONE;
}

static int core_killer(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  CHECK(g_victim != NULL);
  CHECK(sched_remove(g_victim) == 0);
  return SCHED_DONE;
}

void test_remove_other(void) {
  g_victim_runs = 0;
  g_victim      = NULL;
  sched_create(NULL, core_killer, NULL);
  g_victim = sched_create(NULL, core_victim, NULL);
  sched_main();
  CHECK(g_victim_runs == 0);
}

static int g_twice_runs;

static int core_twice(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_twice_runs++;
  return SCHED_DONE;
}

void test_remove_twice(void) {
  g_twice_runs   = 0;
  sched_task_t *task = sched_create(NULL, core_twice, NULL);
  CHECK(sched_remove(task) == 0);
  CHECK(sched_remove(task) == 1);
  sched_main();
  CHECK(g_twice_runs == 0);
}

void test_reuse(void) {
  g_runs = 0;
  sched_create(NULL, core_once, NULL);
  sched_main();
  CHECK(g_runs == 1);

  g_runs = 0;
  sched_create(NULL, core_once, NULL);
  sched_main();
  CHECK(g_runs == 1);
}

static int g_child_runs;
static int g_parent_runs;

static int core_child(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_child_runs++;
  return SCHED_DONE;
}

static int core_parent(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_parent_runs++;
  if (g_parent_runs == 1) {
    CHECK(sched_create(NULL, core_child, NULL) != NULL);
    return SCHED_YIELD;
  }
  return SCHED_DONE;
}

void test_spawn_child(void) {
  g_child_runs  = 0;
  g_parent_runs = 0;
  sched_create(NULL, core_parent, NULL);
  sched_main();
  CHECK(g_parent_runs == 2);
  CHECK(g_child_runs == 1);
}
