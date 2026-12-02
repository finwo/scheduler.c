#include "test.h"

static int g_zero_runs;

static int timer_zero(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (++g_zero_runs == 1) return sched_sleep(0);
  return SCHED_DONE;
}

void test_sleep_zero(void) {
  g_zero_runs = 0;
  sched_create(NULL, timer_zero, NULL);
  sched_main();
  CHECK(g_zero_runs == 2);
}

static int     g_elapsed_runs;
static int64_t g_elapsed_start;

static int timer_elapsed(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (++g_elapsed_runs == 1) {
    g_elapsed_start = sched_now_ms();
    return sched_sleep(50);
  }
  CHECK(sched_now_ms() - g_elapsed_start >= 40);
  return SCHED_DONE;
}

void test_sleep_elapsed(void) {
  g_elapsed_runs = 0;
  sched_create(NULL, timer_elapsed, NULL);
  sched_main();
  CHECK(g_elapsed_runs == 2);
}

static int timer_negative_inside(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  CHECK(sched_sleep(-1) == SCHED_ERROR);
  return SCHED_DONE;
}

void test_sleep_negative(void) {
  CHECK(sched_sleep(-1) == SCHED_ERROR);
  sched_create(NULL, timer_negative_inside, NULL);
  sched_main();
}

static int g_torder[8];
static int g_torder_n;
static int g_truns[4];

static int timer_order(int64_t ts, sched_task_t *task) {
  (void)ts;
  int id = (int)(intptr_t)task->udata;
  if (g_truns[id]++ == 0) return sched_sleep((4 - id) * 30);
  g_torder[g_torder_n++] = id;
  return SCHED_DONE;
}

void test_sleep_order(void) {
  g_torder_n = 0;
  memset(g_truns, 0, sizeof(g_truns));
  for (int i = 1; i <= 3; i++) sched_create(NULL, timer_order, (void *)(intptr_t)i);
  sched_main();
  CHECK(g_torder_n == 3);
  CHECK(g_torder[0] == 3);
  CHECK(g_torder[1] == 2);
  CHECK(g_torder[2] == 1);
}

static sched_task_t *g_sleep_victim;
static int        g_sleep_victim_runs;
static int        g_sleep_killer_runs;

static int timer_victim(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  g_sleep_victim_runs++;
  return sched_sleep(50);
}

static int timer_killer(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  if (g_sleep_killer_runs++ == 0) return sched_sleep(10);
  CHECK(sched_remove(g_sleep_victim) == 0);
  return SCHED_DONE;
}

void test_sleep_removed(void) {
  g_sleep_victim_runs = 0;
  g_sleep_killer_runs = 0;
  g_sleep_victim      = sched_create(NULL, timer_victim, NULL);
  sched_create(NULL, timer_killer, NULL);
  sched_main();
  CHECK(g_sleep_victim_runs == 1);
}
