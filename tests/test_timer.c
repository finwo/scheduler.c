#include "test.h"

static int64_t g_elapsed;

static void delay_task(void *udata) {
  (void)udata;
  int64_t t0 = sched_now_ms();
  sched_delay(120);
  g_elapsed = sched_now_ms() - t0;
}

void test_delay_elapsed(void) {
  g_elapsed = 0;
  sched_spawn(delay_task, NULL);
  sched_main();
  CHECK(g_elapsed >= 110);
}

static int g_returned;

static void zero_task(void *udata) {
  (void)udata;
  CHECK(sched_delay(0) == 0);
  g_returned = 1;
}

void test_delay_zero(void) {
  g_returned = 0;
  sched_spawn(zero_task, NULL);
  sched_main();
  CHECK(g_returned == 1);
}

static void negative_task(void *udata) {
  (void)udata;
  CHECK(sched_delay(-5) == 0);
  g_returned = 1;
}

void test_delay_negative(void) {
  CHECK(sched_delay(-1) == -1);  // outside a task
  g_returned = 0;
  sched_spawn(negative_task, NULL);
  sched_main();
  CHECK(g_returned == 1);
}

static char g_order[8];
static int  g_order_n;

static void later_task(void *udata) {
  (void)udata;
  sched_delay(80);
  g_order[g_order_n++] = 'B';
}

static void sooner_task(void *udata) {
  (void)udata;
  sched_delay(20);
  g_order[g_order_n++] = 'A';
}

void test_delay_order(void) {
  g_order_n    = 0;
  g_order[0]   = '\0';
  sched_spawn(later_task, NULL);
  sched_spawn(sooner_task, NULL);
  sched_main();
  g_order[g_order_n] = '\0';
  CHECK(strcmp(g_order, "AB") == 0);
}

static int           g_runs;
static sched_task_t *g_victim;

static void delay_victim(void *udata) {
  (void)udata;
  sched_delay(200);
  g_runs++;
}

static void delay_killer(void *udata) {
  (void)udata;
  sched_delay(20);
  CHECK(sched_remove(g_victim) == 0);
}

void test_delay_removed(void) {
  g_runs   = 0;
  g_victim = sched_spawn(delay_victim, NULL);
  sched_spawn(delay_killer, NULL);
  sched_main();
  CHECK(g_runs == 0);
}
