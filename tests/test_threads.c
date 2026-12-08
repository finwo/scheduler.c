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

static void thread_job(void *udata) {
  ThreadJob *job = udata;
  while (job->runs < 4) {
    job->runs++;
    sched_cede();
  }
}

void test_threads_complete(void) {
  enum { JOBS = 16, WORKERS = 4 };
  ThreadJob jobs[JOBS];
  pthread_t workers[WORKERS];

  memset(jobs, 0, sizeof(jobs));
  for (int i = 0; i < JOBS; i++)
    CHECK(sched_spawn(thread_job, &jobs[i]) != NULL);
  for (int i = 0; i < WORKERS; i++)
    CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);
  for (int i = 0; i < WORKERS; i++)
    CHECK(pthread_join(workers[i], NULL) == 0);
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

static void thread_consumer(void *udata) {
  ThreadConsumer *c = udata;
  while (c->runs < c->want) {
    sched_sem_await(&g_th_sem);
    c->runs++;
  }
}

static void thread_producer(void *udata) {
  ThreadProducer *p = udata;
  while (p->runs < p->want) {
    p->runs++;
    sched_sem_signal(&g_th_sem, 1);
    sched_delay(1);
  }
}

void test_threads_sem(void) {
  enum { WORKERS = 4 };
  ThreadConsumer consumers[2] = {{0, 5}, {0, 5}};
  ThreadProducer producer     = {0, 10};
  pthread_t      workers[WORKERS];

  sched_sem_init(&g_th_sem, 0);
  for (int i = 0; i < 2; i++)
    sched_spawn(thread_consumer, &consumers[i]);
  sched_spawn(thread_producer, &producer);

  for (int i = 0; i < WORKERS; i++)
    CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);
  for (int i = 0; i < WORKERS; i++)
    CHECK(pthread_join(workers[i], NULL) == 0);

  CHECK(consumers[0].runs == 5);
  CHECK(consumers[1].runs == 5);
  CHECK(producer.runs == 10);
}

#else

void test_threads_complete(void) {}
void test_threads_sem(void) {}

#endif  // SCHED_PTHREAD

#if SCHED_PTHREAD && SCHED_HAVE_FDS

typedef struct {
  int fd;
} ThreadFd;

#define FD_WATCH_TASKS 8

static void thread_fd_watch(void *udata) {
  ThreadFd *w = udata;
  sched_fd_await(w->fd, POLLIN);
}

// Park watchers on a pipe, remove them from outside sched_main while other
// threads are polling, then make the fd readable. Exercises the poll buffer's
// task owners across the blocking poll.
void test_threads_fd(void) {
  enum { ROUNDS = 10, WORKERS = 4 };

  for (int round = 0; round < ROUNDS; round++) {
    int           p[2];
    ThreadFd      w;
    sched_task_t *tasks[FD_WATCH_TASKS];
    pthread_t     workers[WORKERS];

    CHECK(test_pipe(p) == 0);
    w.fd = p[0];
    for (int i = 0; i < FD_WATCH_TASKS; i++) {
      tasks[i] = sched_spawn(thread_fd_watch, &w);
      CHECK(tasks[i] != NULL);
    }
    for (int i = 0; i < WORKERS; i++)
      CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);

    test_sleep_ms(20);

    for (int i = 0; i < FD_WATCH_TASKS; i++) sched_remove(tasks[i]);
    CHECK(write(p[1], "x", 1) == 1);

    for (int i = 0; i < WORKERS; i++)
      CHECK(pthread_join(workers[i], NULL) == 0);

    close(p[0]);
    close(p[1]);
  }
}

typedef struct {
  int fd;
  int hits;
  int stale;
} ThreadSet;

#define FDSET_WATCH_TASKS 4

static void thread_fdset_watch(void *udata) {
  ThreadSet *w = udata;
  for (;;) {
    struct pollfd pfd;
    pfd.fd      = w->fd;
    pfd.events  = POLLIN;
    pfd.revents = 0;
    int n       = sched_fd_set_await(&pfd, 1, 200);
    if (n <= 0) return;
    char c;
    if (read(w->fd, &c, 1) != 1) {
      w->stale++;
      return;
    }
    w->hits++;
  }
}

// Re-arm the same stack array across several scheduler threads while the
// test removes watchers from outside sched_main.
void test_threads_fdset(void) {
  enum { ROUNDS = 8, WORKERS = 4, WRITES = 8 };

  for (int round = 0; round < ROUNDS; round++) {
    int           p[FDSET_WATCH_TASKS][2];
    ThreadSet     w[FDSET_WATCH_TASKS];
    sched_task_t *tasks[FDSET_WATCH_TASKS];
    pthread_t     workers[WORKERS];

    for (int i = 0; i < FDSET_WATCH_TASKS; i++) {
      CHECK(test_pipe(p[i]) == 0);
      w[i].fd    = p[i][0];
      w[i].hits  = 0;
      w[i].stale = 0;
      tasks[i]   = sched_spawn(thread_fdset_watch, &w[i]);
      CHECK(tasks[i] != NULL);
    }
    for (int i = 0; i < WORKERS; i++)
      CHECK(pthread_create(&workers[i], NULL, thread_main, NULL) == 0);

    for (int k = 0; k < WRITES; k++) {
      for (int i = 0; i < FDSET_WATCH_TASKS; i++)
        CHECK(write(p[i][1], "x", 1) == 1);
      test_sleep_ms(1);
    }

    for (int i = 0; i < FDSET_WATCH_TASKS; i++) sched_remove(tasks[i]);
    for (int i = 0; i < WORKERS; i++)
      CHECK(pthread_join(workers[i], NULL) == 0);

    for (int i = 0; i < FDSET_WATCH_TASKS; i++) {
      CHECK(w[i].stale == 0);
      CHECK(w[i].hits > 0);
      close(p[i][0]);
      close(p[i][1]);
    }
  }
}

#else

void test_threads_fd(void) {}
void test_threads_fdset(void) {}

#endif
