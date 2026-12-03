#include <stdio.h>

#include "scheduler.h"
#include "sched-sem.h"

static struct sched_sem sem;

static void consumer(void *udata) {
  (void)udata;
  for (int i = 0; i < 4; i++) {
    sched_sem_await(&sem);
    printf("consumed %d\n", i);
  }
}

static void producer(void *udata) {
  (void)udata;
  for (int i = 0; i < 4; i++) {
    sched_delay(150);
    printf("signalling %d\n", i);
    sched_sem_signal(&sem, 1);
  }
}

int main(void) {
  sched_init();
  sched_sem_init(&sem, 0);
  sched_spawn(consumer, NULL);
  sched_spawn(producer, NULL);
  return sched_main();
}
