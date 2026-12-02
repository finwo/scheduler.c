#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "src/scheduler.h"

#define WORKERS 4
#define JOBS    8

typedef struct {
  int id;
  int runs;
} Job;

static int job(int64_t ts, pt_task_t *task) {
  Job *j = task->udata;
  (void)ts;

  j->runs++;
  printf("job %d on thread %lu (run %d)\n", j->id, (unsigned long)pthread_self(), j->runs);

  if (j->runs >= 3) {
    free(j);
    return SCHED_DONE;
  }
  return sched_sleep(50);
}

static void *worker(void *arg) {
  (void)arg;
  sched_main();
  return NULL;
}

int main(void) {
  for (int i = 0; i < JOBS; i++) {
    Job *j = calloc(1, sizeof(Job));
    j->id  = i;
    sched_create(job, j);
  }

  pthread_t threads[WORKERS];
  for (int i = 0; i < WORKERS; i++) pthread_create(&threads[i], NULL, worker, NULL);
  for (int i = 0; i < WORKERS; i++) pthread_join(threads[i], NULL);

  sched_shutdown();
  return 0;
}
