#include "scheduler.h"

#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include "scheduler-internal.h"

struct sched_state sched = {
#if SCHED_PTHREAD
    .lock = PTHREAD_MUTEX_INITIALIZER,
#endif
    .wake = {-1, -1},
};

SCHED_TLS pt_task_t *sched_current_task = NULL;

// Per-thread poll buffer, reused across rounds.
static SCHED_TLS struct pollfd *sched_pfds;
static SCHED_TLS int            sched_pfds_cap;

static int sched_pfds_reserve(int need) {
  if (need <= sched_pfds_cap) return 0;
  int cap = sched_pfds_cap ? sched_pfds_cap : 16;
  while (cap < need) cap *= 2;
  struct pollfd *pfds = realloc(sched_pfds, (size_t)cap * sizeof(*pfds));
  if (!pfds) return -1;
  sched_pfds     = pfds;
  sched_pfds_cap = cap;
  return 0;
}

int64_t sched_now_ms(void) {
  struct timeval now;
  gettimeofday(&now, NULL);
  return (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;
}

// lock held
static int sched_ensure(void) {
  if (sched.wake[0] >= 0) return 0;
  if (pipe(sched.wake) < 0) {
    sched.wake[0] = -1;
    sched.wake[1] = -1;
    return -1;
  }
  for (int i = 0; i < 2; i++) {
    int flags = fcntl(sched.wake[i], F_GETFL, 0);
    if (flags >= 0) fcntl(sched.wake[i], F_SETFL, flags | O_NONBLOCK);
  }
  return 0;
}

static void sched_free_slot(int idx) {
  free(sched.tasks[idx]->fds);
  free(sched.tasks[idx]);
  sched.tasks[idx]          = sched.tasks[--sched.ntasks];
  sched.tasks[sched.ntasks] = NULL;
}

// first index whose key is not below key
static int sched_find(struct sched_wait *list, int n, int64_t key) {
  int lo = 0;
  int hi = n;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (list[mid].key < key)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

// first index whose key is above key
static int sched_find_gt(struct sched_wait *list, int n, int64_t key) {
  int lo = 0;
  int hi = n;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (list[mid].key <= key)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

static void sched_wait_add(struct sched_wait **list, int *n, int *cap, int64_t key, pt_task_t *task) {
  int i = sched_find(*list, *n, key);
  if (i == *n || (*list)[i].key != key) {
    if (*n == *cap) {
      int                size  = *cap ? *cap * 2 : 16;
      struct sched_wait *grown = realloc(*list, (size_t)size * sizeof(**list));
      if (!grown) return;
      *list = grown;
      *cap  = size;
    }
    memmove(&(*list)[i + 1], &(*list)[i], (size_t)(*n - i) * sizeof(**list));
    (*list)[i].key   = key;
    (*list)[i].tasks = NULL;
    (*list)[i].n     = 0;
    (*list)[i].cap   = 0;
    (*n)++;
  }

  struct sched_wait *node = &(*list)[i];
  for (int j = 0; j < node->n; j++) {
    if (node->tasks[j] == task) return;
  }
  if (node->n == node->cap) {
    int         size  = node->cap ? node->cap * 2 : 4;
    pt_task_t **grown = realloc(node->tasks, (size_t)size * sizeof(*grown));
    if (!grown) return;
    node->tasks = grown;
    node->cap   = size;
  }
  node->tasks[node->n++] = task;
  task->references++;
}

// move a waiting task to runnable; no-op for any other state
static void sched_wake_task(pt_task_t *task) {
  if (task->state != TASK_WAITING) return;
  task->state = TASK_RUNNABLE;
  sched.runnable++;
}

static void sched_wait_fire(struct sched_wait *node) {
  for (int i = 0; i < node->n; i++) {
    node->tasks[i]->references--;
    sched_wake_task(node->tasks[i]);
  }
  node->n = 0;
}

// Pull a dying task out of every index it is listed in.
static void sched_purge(pt_task_t *task) {
  for (int i = 0; i < task->nfds; i++) {
    int idx = sched_find(sched.fds, sched.fds_n, task->fds[i]);
    if (idx == sched.fds_n || sched.fds[idx].key != task->fds[i]) continue;
    struct sched_wait *node = &sched.fds[idx];
    for (int j = 0; j < node->n; j++) {
      if (node->tasks[j] != task) continue;
      node->tasks[j] = node->tasks[--node->n];
      task->references--;
      break;
    }
  }
  for (int i = 0; i < sched.delays_n; i++) {
    struct sched_wait *node = &sched.delays[i];
    for (int j = 0; j < node->n; j++) {
      if (node->tasks[j] != task) continue;
      node->tasks[j] = node->tasks[--node->n];
      task->references--;
      break;
    }
  }
}

static void sched_mark_free(pt_task_t *task) {
  task->state = TASK_FREE;
  sched.live--;
  sched_purge(task);
  sched_wake();
}

// Round-robin pickup of the next runnable task, reclaiming exited slots
// that nothing references.
static pt_task_t *sched_claim(void) {
  for (int i = 0; i < sched.ntasks;) {
    int        idx = (sched.rr + i) % sched.ntasks;
    pt_task_t *t   = sched.tasks[idx];

    if (t->state == TASK_FREE) {
      if (t->references > 0) {
        i++;
        continue;
      }
      sched_free_slot(idx);
      continue;
    }
    if (t->state != TASK_RUNNABLE) {
      i++;
      continue;
    }

    t->state = TASK_RUNNING;
    sched.runnable--;
    sched.rr = (idx + 1) % sched.ntasks;
    return t;
  }
  return NULL;
}

// A watched fd closed underneath its waiters.
static void sched_fd_bad(int fd) {
  int idx = sched_find(sched.fds, sched.fds_n, fd);
  if (idx == sched.fds_n || sched.fds[idx].key != fd) return;
  struct sched_wait *node = &sched.fds[idx];

  for (int i = 0; i < node->n; i++) {
    pt_task_t *t = node->tasks[i];
    for (int j = 0; j < t->nfds; j++) {
      if (t->fds[j] != fd) continue;
      t->fds[j] = t->fds[--t->nfds];
      j--;
    }
    t->references--;
    if (t->nfds == 0) sched_wake_task(t);
  }
  node->n = 0;
}

// Blocking poll over the fd index and wake pipe.
static void sched_poll(void) {
  SCHED_LOCK();
  if (sched.runnable || sched.live == 0) {
    SCHED_UNLOCK();
    return;
  }
  if (sched_pfds_reserve(1) < 0) {
    SCHED_UNLOCK();
    return;
  }

  int cnt                 = 0;
  sched_pfds[cnt].fd      = sched.wake[0];
  sched_pfds[cnt].events  = POLLIN;
  sched_pfds[cnt].revents = 0;
  cnt++;
  for (int i = 0; i < sched.fds_n; i++) {
    if (!sched.fds[i].n) continue;
    if (sched_pfds_reserve(cnt + 1) < 0) {
      SCHED_UNLOCK();
      return;
    }
    sched_pfds[cnt].fd      = (int)sched.fds[i].key;
    sched_pfds[cnt].events  = POLLIN;
    sched_pfds[cnt].revents = 0;
    cnt++;
  }

  int timeout = -1;
  if (sched.delays_n) {
    int64_t delta = sched.delays[0].key - sched_now_ms();
    if (delta < 0) delta = 0;
    timeout = delta > INT32_MAX ? INT32_MAX : (int)delta;
  }

  sched.idle++;
  SCHED_UNLOCK();

  poll(sched_pfds, (nfds_t)cnt, timeout);

  char buf[64];
  while (read(sched.wake[0], buf, sizeof(buf)) > 0) {
  }

  SCHED_LOCK();
  sched.idle--;
  for (int i = 1; i < cnt; i++) {
    short rev = sched_pfds[i].revents;
    if (rev & POLLNVAL) {
      sched_fd_bad(sched_pfds[i].fd);
    } else if (rev & (POLLIN | POLLERR | POLLHUP)) {
      int idx = sched_find(sched.fds, sched.fds_n, sched_pfds[i].fd);
      if (idx < sched.fds_n && sched.fds[idx].key == sched_pfds[i].fd) sched_wait_fire(&sched.fds[idx]);
    }
  }

  int cut = sched_find_gt(sched.delays, sched.delays_n, sched_now_ms());
  for (int i = 0; i < cut; i++) {
    sched_wait_fire(&sched.delays[i]);
    free(sched.delays[i].tasks);
  }
  if (cut) {
    memmove(&sched.delays[0], &sched.delays[cut], (size_t)(sched.delays_n - cut) * sizeof(*sched.delays));
    sched.delays_n -= cut;
  }
  SCHED_UNLOCK();
}

static void sched_finish(pt_task_t *task, int rc) {
  SCHED_LOCK();
  if (task->kill || rc != SCHED_YIELD) {
    sched_mark_free(task);
  } else if (task->state == TASK_RUNNING) {
    if (task->nfds > 0) {
      for (int i = 0; i < task->nfds; i++) sched_wait_add(&sched.fds, &sched.fds_n, &sched.fds_cap, task->fds[i], task);
      task->state = TASK_WAITING;
      sched_wake();
    } else {
      task->state = TASK_RUNNABLE;
      if (sched.runnable++ == 0) sched_wake();
    }
  }
  SCHED_UNLOCK();
}

pt_task_t *sched_create(pt_task_fn fn, void *udata) {
  if (!fn) return NULL;

  pt_task_t *task = calloc(1, sizeof(*task));
  if (!task) return NULL;
  task->func  = fn;
  task->udata = udata;
  task->state = TASK_RUNNABLE;

  SCHED_LOCK();
  if (sched_ensure() < 0) {
    SCHED_UNLOCK();
    free(task);
    return NULL;
  }
  if (sched.ntasks == sched.cap) {
    int         cap   = sched.cap ? sched.cap * 2 : 16;
    pt_task_t **tasks = realloc(sched.tasks, (size_t)cap * sizeof(*tasks));
    if (!tasks) {
      SCHED_UNLOCK();
      free(task);
      return NULL;
    }
    sched.tasks = tasks;
    sched.cap   = cap;
  }
  sched.tasks[sched.ntasks++] = task;
  sched.live++;
  if (sched.runnable++ == 0) sched_wake();
  SCHED_UNLOCK();

  return task;
}

int sched_remove(pt_task_t *task) {
  if (!task) return 1;

  SCHED_LOCK();
  if (task->state == TASK_FREE) {
    SCHED_UNLOCK();
    return 1;
  }
  if (task->state == TASK_RUNNING) {
    task->kill = 1;
    SCHED_UNLOCK();
    return 0;
  }
  if (task->state == TASK_RUNNABLE) sched.runnable--;
  sched_mark_free(task);
  SCHED_UNLOCK();
  return 0;
}

int sched_watch(int *fds) {
  pt_task_t *task = sched_current_task;
  if (!task) return -1;

  int count = fds ? fds[0] : 0;
  if (count < 0) return -1;

  int *copy = NULL;
  if (count > 0) {
    copy = calloc((size_t)count, sizeof(int));
    if (!copy) return -1;
    int kept = 0;
    for (int i = 0; i < count; i++) {
      if (fds[i + 1] >= 0) copy[kept++] = fds[i + 1];
    }
    count = kept;
  }

  SCHED_LOCK();
  free(task->fds);
  task->fds  = copy;
  task->nfds = count;
  SCHED_UNLOCK();
  return 0;
}

int sched_unwatch(void) {
  return sched_watch(NULL);
}

int sched_sleep(int64_t ms) {
  if (ms < 0) return SCHED_ERROR;
  pt_task_t *task = sched_current_task;
  if (!task) return SCHED_ERROR;

  SCHED_LOCK();
  sched_wait_add(&sched.delays, &sched.delays_n, &sched.delays_cap, sched_now_ms() + ms, task);
  task->state = TASK_WAITING;
  sched_wake();
  SCHED_UNLOCK();

  return SCHED_YIELD;
}

int sched_main(void) {
  SCHED_LOCK();
  if (sched_ensure() < 0) {
    SCHED_UNLOCK();
    return -1;
  }
  sched.threads++;

  for (;;) {
    if (sched.runnable) {
      pt_task_t *task = sched_claim();
      SCHED_UNLOCK();
      sched_current_task = task;
      int rc             = task->func(sched_now_ms(), task);
      sched_current_task = NULL;
      sched_finish(task, rc);
      SCHED_LOCK();
      continue;
    }

    if (sched.live == 0) break;

    SCHED_UNLOCK();
    sched_poll();
    SCHED_LOCK();
  }

  sched.threads--;
  sched_wake();
  SCHED_UNLOCK();
  return 0;
}

int sched_shutdown(void) {
  SCHED_LOCK();
  if (sched.threads > 0 || sched.live > 0) {
    SCHED_UNLOCK();
    return -1;
  }

  for (int i = 0; i < sched.ntasks; i++) {
    free(sched.tasks[i]->fds);
    free(sched.tasks[i]);
  }
  free(sched.tasks);
  for (int i = 0; i < sched.fds_n; i++) free(sched.fds[i].tasks);
  for (int i = 0; i < sched.delays_n; i++) free(sched.delays[i].tasks);
  free(sched.fds);
  free(sched.delays);
  free(sched_pfds);
  sched_pfds     = NULL;
  sched_pfds_cap = 0;
  if (sched.wake[0] >= 0) close(sched.wake[0]);
  if (sched.wake[1] >= 0) close(sched.wake[1]);

  sched.tasks      = NULL;
  sched.ntasks     = 0;
  sched.cap        = 0;
  sched.rr         = 0;
  sched.runnable   = 0;
  sched.fds        = NULL;
  sched.fds_n      = 0;
  sched.fds_cap    = 0;
  sched.delays     = NULL;
  sched.delays_n   = 0;
  sched.delays_cap = 0;
  sched.wake[0]    = -1;
  sched.wake[1]    = -1;

  SCHED_UNLOCK();
  return 0;
}
