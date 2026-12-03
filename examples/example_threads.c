#include <pthread.h>
#include <stdio.h>

#include "scheduler.h"

#define JOBS    16
#define WORKERS 4

static int done;

static void job(void *udata) {
  (void)udata;
  for (int i = 0; i < 3; i++) sched_delay(10);
  done++;
}

static void *worker(void *arg) {
  (void)arg;
  sched_main();
  return NULL;
}

int main(void) {
  pthread_t workers[WORKERS];

  sched_init();
  for (int i = 0; i < JOBS; i++) sched_spawn(job, NULL);
  for (int i = 0; i < WORKERS; i++)
    pthread_create(&workers[i], NULL, worker, NULL);
  for (int i = 0; i < WORKERS; i++) pthread_join(workers[i], NULL);

  printf("jobs done: %d/%d\n", done, JOBS);
  return done == JOBS ? 0 : 1;
}
