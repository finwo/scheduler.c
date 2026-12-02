#include "test.h"

void test_sem_value(void) {
  struct sched_sem sem;
  sched_sem_init(&sem, 2);
  CHECK(sched_sem_consume(&sem, 1) == 1);
  CHECK(sched_sem_consume(&sem, 5) == 1);
  CHECK(sched_sem_consume(&sem, 1) == 0);
  sched_sem_signal(&sem, 3);
  CHECK(sched_sem_consume(&sem, 5) == 3);
  CHECK(sched_sem_consume(&sem, 1) == 0);
  sched_sem_signal(&sem, 0);
  sched_sem_signal(NULL, 1);
  CHECK(sched_sem_consume(NULL, 1) == 0);
}

static struct sched_sem g_sem;
static int              g_sem_runs;

static int sem_consumer(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  sched_sem_wait(&g_sem);
  g_sem_runs++;
  return SCHED_DONE;
}

static int sem_producer(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  sched_sem_signal(&g_sem, 1);
  return SCHED_DONE;
}

void test_sem_wait(void) {
  sched_sem_init(&g_sem, 0);
  g_sem_runs = 0;
  sched_create(NULL, sem_consumer, NULL);
  sched_create(NULL, sem_producer, NULL);
  sched_main();
  CHECK(g_sem_runs == 1);
}

static int g_sem_runs2;

static int sem_consumer2(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  sched_sem_wait(&g_sem);
  g_sem_runs2++;
  return SCHED_DONE;
}

static int sem_producer2(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  sched_sem_signal(&g_sem, 2);
  return SCHED_DONE;
}

void test_sem_multi(void) {
  sched_sem_init(&g_sem, 0);
  g_sem_runs2 = 0;
  sched_create(NULL, sem_consumer2, NULL);
  sched_create(NULL, sem_consumer2, NULL);
  sched_create(NULL, sem_producer2, NULL);
  sched_main();
  CHECK(g_sem_runs2 == 2);
}
