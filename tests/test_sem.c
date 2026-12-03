#include "test.h"

static struct sched_sem g_sem;
static int              g_taken;

static void consumer(void *udata) {
  (void)udata;
  CHECK(sched_sem_await(&g_sem) == 0);
  g_taken++;
}

static void producer(void *udata) {
  (void)udata;
  sched_delay(50);
  sched_sem_signal(&g_sem, 1);
}

void test_sem_value(void) {
  sched_sem_init(&g_sem, 3);
  CHECK(g_sem.value == 3);
  sched_sem_signal(&g_sem, 2);
  CHECK(g_sem.value == 5);
}

void test_sem_wait(void) {
  sched_sem_init(&g_sem, 0);
  g_taken = 0;
  sched_spawn(consumer, NULL);
  sched_spawn(producer, NULL);
  sched_main();
  CHECK(g_taken == 1);
}

static void producer_multi(void *udata) {
  (void)udata;
  sched_delay(50);
  sched_sem_signal(&g_sem, 3);
}

void test_sem_multi(void) {
  sched_sem_init(&g_sem, 0);
  g_taken = 0;
  sched_spawn(consumer, NULL);
  sched_spawn(consumer, NULL);
  sched_spawn(consumer, NULL);
  sched_spawn(producer_multi, NULL);
  sched_main();
  CHECK(g_taken == 3);
}
