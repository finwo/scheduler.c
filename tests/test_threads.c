#include "test.h"

#if SCHED_PTHREAD

#include <pthread.h>

static void *thread_main(void *arg) {
  (void)arg;
  sched_main();
  return NULL;
}

typedef struct {
  int runs;
} ThreadJob;

static int thread_job(int64_t ts, sched_task_t *task) {
  (void)ts;
  ThreadJob *job = task->udata;
  if (++job->runs < 4) return SCHED_YIELD;
  return SCHED_DONE;
}

void test_threads_complete(void) {
  enum { JOBS = 16, WORKERS = 4 };
  ThreadJob jobs[JOBS];
  pthread_t workers[WORKERS];

  memset(jobs, 0, sizeof(jobs));
  for (int i = 0; i < JOBS; i++) sched_create(NULL, thread_job, &jobs[i]);
  for (int i = 0; i < WORKERS; i++) CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);
  for (int i = 0; i < WORKERS; i++) CHECK(pthread_join(workers[i], NULL) == 0);
  for (int i = 0; i < JOBS; i++) CHECK(jobs[i].runs == 4);
}

static struct sched_sem g_th_sem;

typedef struct {
  int runs;
  int want;
} ThreadConsumer;

typedef struct {
  int runs;
  int want;
} ThreadProducer;

static int thread_consumer(int64_t ts, sched_task_t *task) {
  (void)ts;
  ThreadConsumer *c = task->udata;
  for (;;) {
    if (c->runs >= c->want) return SCHED_DONE;
    if (sched_sem_consume(&g_th_sem, 1) == 0) return SCHED_YIELD;
    c->runs++;
  }
}

static int thread_producer(int64_t ts, sched_task_t *task) {
  (void)ts;
  ThreadProducer *p = task->udata;
  if (p->runs >= p->want) return SCHED_DONE;
  p->runs++;
  sched_sem_signal(&g_th_sem, 1);
  return sched_sleep(1);
}

void test_threads_sem(void) {
  enum { WORKERS = 4 };
  ThreadConsumer consumers[2] = {{0, 5}, {0, 5}};
  ThreadProducer producer     = {0, 10};
  pthread_t      workers[WORKERS];

  sched_sem_init(&g_th_sem, 0);
  for (int i = 0; i < 2; i++) sched_create(NULL, thread_consumer, &consumers[i]);
  sched_create(NULL, thread_producer, &producer);

  for (int i = 0; i < WORKERS; i++) CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);
  for (int i = 0; i < WORKERS; i++) CHECK(pthread_join(workers[i], NULL) == 0);

  CHECK(consumers[0].runs == 5);
  CHECK(consumers[1].runs == 5);
  CHECK(producer.runs == 10);
}

#else

void test_threads_complete(void) {}
void test_threads_sem(void) {}

#endif

#if SCHED_PTHREAD && SCHED_HAVE_FDS

typedef struct {
  int fd;
} ThreadFd;

#define FD_WATCH_TASKS 8
#define FD_WATCH_FDS   64

static int thread_fd_watch(int64_t ts, sched_task_t *task) {
  (void)ts;
  ThreadFd *w = task->udata;
  int       fds[FD_WATCH_FDS + 1];
  fds[0] = FD_WATCH_FDS;
  for (int i = 0; i < FD_WATCH_FDS; i++) fds[i + 1] = w->fd;
  sched_watch(fds);
  return SCHED_YIELD;
}

// Park watchers on a pipe, remove them from outside sched_main while other
// threads are polling, then make the fd readable. Exercises the poll buffer's
// task owners across the blocking poll. Each watcher registers many duplicate
// fds so the post-poll owner pass is long enough for another thread to free a
// task while it is still being walked.
void test_threads_fd(void) {
  enum { ROUNDS = 10, WORKERS = 4 };

  for (int round = 0; round < ROUNDS; round++) {
    int           p[2];
    ThreadFd      fds[FD_WATCH_TASKS];
    sched_task_t *tasks[FD_WATCH_TASKS];
    pthread_t     workers[WORKERS];

    CHECK(test_pipe(p) == 0);
    for (int i = 0; i < FD_WATCH_TASKS; i++) {
      fds[i].fd = p[0];
      tasks[i]  = sched_create(NULL, thread_fd_watch, &fds[i]);
      CHECK(tasks[i] != NULL);
    }
    for (int i = 0; i < WORKERS; i++) CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);

    test_sleep_ms(20);

    for (int i = 0; i < FD_WATCH_TASKS; i++) sched_remove(tasks[i]);
    CHECK(write(p[1], "x", 1) == 1);

    for (int i = 0; i < WORKERS; i++) CHECK(pthread_join(workers[i], NULL) == 0);

    close(p[0]);
    close(p[1]);
  }
}

#else

void test_threads_fd(void) {}

#endif
