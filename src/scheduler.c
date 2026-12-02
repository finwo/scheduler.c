#include "scheduler.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if SCHED_HAVE_FDS
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

#if !SCHED_CLOCK_UPTIME
#include <sys/time.h>
#endif

#if !SCHED_HAVE_FDS && !SCHED_HAVE_EVENTS
#include <time.h>
#endif

#include "scheduler-internal.h"

#if SCHED_HAVE_SPINLOCK
spin_lock_t *sched_spinlock;
uint32_t     sched_irq_flags[SCHED_MAX_CORES];
#elif SCHED_PTHREAD
pthread_mutex_t sched_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

struct sched_state sched = {
#if SCHED_HAVE_FDS
    .wake = {-1, -1},
#endif
};

#if !SCHED_DYNAMIC_TASK
sched_task_t sched_table[SCHED_TASK_LIMIT];
#endif

#if SCHED_HAVE_TLS
SCHED_TLS sched_task_t *sched_current_task = NULL;
#else
sched_task_t *sched_current[SCHED_MAX_CORES];
#endif

#if SCHED_HAVE_FDS
// Per-thread poll buffers, reused across rounds. Owners sit before the
// pollfd array in the same allocation.
static SCHED_TLS struct pollfd  *sched_pfds;
static SCHED_TLS sched_task_t **sched_pfd_owners;
static SCHED_TLS int             sched_pfds_cap;

static int sched_pfds_reserve(int need) {
  if (need <= sched_pfds_cap) return 0;
  int cap = sched_pfds_cap ? sched_pfds_cap : 16;
  while (cap < need) cap *= 2;
  size_t bytes = (size_t)cap * (sizeof(*sched_pfd_owners) + sizeof(*sched_pfds));
  sched_task_t **owners = realloc(sched_pfd_owners, bytes);
  if (!owners) return -1;
  sched_pfd_owners = owners;
  sched_pfds       = (struct pollfd *)(owners + cap);
  sched_pfds_cap   = cap;
  return 0;
}
#endif

#if SCHED_HAVE_ALARM
static int sched_alarm = -1;

// Alarm IRQ context; no locking.
static void sched_alarm_cb(unsigned int alarm_num) {
  (void)alarm_num;
  sched.alarm_at = 0;
  __sev();
}
#endif

int64_t sched_now_ms(void) {
#if SCHED_CLOCK_UPTIME
  return (int64_t)(time_us_64() / 1000);
#else
  struct timeval now;
  gettimeofday(&now, NULL);
  return (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;
#endif
}

void sched_init(void) {
#if SCHED_HAVE_SPINLOCK
  if (sched_spinlock) return;
  sched_spinlock = spin_lock_instance(spin_lock_claim_unused(true));
#endif
#if SCHED_HAVE_ALARM
  sched_alarm = hardware_alarm_claim_unused(true);
  hardware_alarm_set_callback((unsigned int)sched_alarm, sched_alarm_cb);
#endif
#if !SCHED_DYNAMIC_TASK
  for (int i = 0; i < SCHED_TASK_LIMIT; i++) sched_table[i].state = TASK_FREE;
#endif
}

// Wake idle pollers or event waiters.
void sched_wake(void) {
#if SCHED_HAVE_FDS
  if (!sched.idle) return;
  char c = 1;
  if (write(sched.wake[1], &c, 1) < 0) {
  }
#elif SCHED_HAVE_EVENTS
  __sev();
#endif
}

#if SCHED_HAVE_FDS
// lock held
static int sched_ensure(void) {
  if (sched.wake[0] >= 0) return 0;
  if (pipe(sched.wake) < 0) return -1;
  for (int i = 0; i < 2; i++) {
    int flags = fcntl(sched.wake[i], F_GETFL, 0);
    if (flags >= 0) fcntl(sched.wake[i], F_SETFL, flags | O_NONBLOCK);
  }
  return 0;
}
#endif

// Move a waiting task to runnable; no-op for any other state.
void sched_wake_task(sched_task_t *task) {
  task->deadline = 0;
  if (task->state != TASK_WAITING) return;
  task->state = TASK_RUNNABLE;
  sched_wake();
}

// lock held: retire a task and free its watch set
static void sched_mark_free(sched_task_t *task) {
  task->state    = TASK_FREE;
  task->deadline = 0;
#if SCHED_HAVE_FDS
  free(task->fds);
  task->fds  = NULL;
  task->nfds = 0;
#endif
  sched.live--;
  sched_wake();
}

// lock held: next runnable task, reclaiming unreferenced exited slots
static sched_task_t *sched_claim(void) {
#if SCHED_DYNAMIC_TASK
  for (int i = 0; i < sched.ntasks;) {
    int        idx = (sched.rr + i) % sched.ntasks;
    sched_task_t *t   = sched.tasks[idx];

    if (t->state == TASK_FREE) {
      if (t->references > 0) {
        i++;
        continue;
      }
      free(t);
      sched.tasks[idx] = sched.tasks[--sched.ntasks];
      sched.tasks[sched.ntasks] = NULL;
      continue;
    }
    if (t->state == TASK_RUNNABLE) {
      t->state = TASK_RUNNING;
      sched.rr = (idx + 1) % sched.ntasks;
      return t;
    }
    i++;
  }
  return NULL;
#else
  for (int i = 0; i < SCHED_TASK_LIMIT; i++) {
    int            idx = (sched.rr + i) % SCHED_TASK_LIMIT;
    sched_task_t  *t   = &sched_table[idx];
    if (t->state == TASK_RUNNABLE) {
      t->state = TASK_RUNNING;
      sched.rr = (idx + 1) % SCHED_TASK_LIMIT;
      return t;
    }
  }
  return NULL;
#endif
}

#if SCHED_HAVE_FDS
// Blocking poll over every waiting task's fds and deadline.
static void sched_poll(void) {
  SCHED_LOCK();

  int need = 1;
  for (int i = 0; i < sched.ntasks; i++) {
    sched_task_t *t = sched.tasks[i];
    if (t->state == TASK_WAITING) need += t->nfds;
  }
  if (sched_pfds_reserve(need) < 0) {
    SCHED_UNLOCK();
    return;
  }

  int cnt                 = 0;
  sched_pfds[cnt].fd      = sched.wake[0];
  sched_pfds[cnt].events  = POLLIN;
  sched_pfds[cnt].revents = 0;
  sched_pfd_owners[cnt]   = NULL;
  cnt++;

  int64_t next = 0;
  for (int i = 0; i < sched.ntasks; i++) {
    sched_task_t *t = sched.tasks[i];
    if (t->state != TASK_WAITING) continue;
    for (int j = 0; j < t->nfds; j++) {
      sched_pfds[cnt].fd      = t->fds[j];
      sched_pfds[cnt].events  = POLLIN;
      sched_pfds[cnt].revents = 0;
      sched_pfd_owners[cnt]   = t;
      t->references++;
      cnt++;
    }
    if (t->deadline > 0 && (!next || t->deadline < next)) next = t->deadline;
  }

  int timeout = -1;
  if (next) {
    int64_t delta = next - sched_now_ms();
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
    if (sched_pfds[i].revents) sched_wake_task(sched_pfd_owners[i]);
    sched_pfd_owners[i]->references--;
  }

  int64_t now = sched_now_ms();
  for (int i = 0; i < sched.ntasks; i++) {
    sched_task_t *t = sched.tasks[i];
    if (t->state == TASK_WAITING && t->deadline > 0 && t->deadline <= now)
      sched_wake_task(t);
  }
  SCHED_UNLOCK();
}

#else  // !SCHED_HAVE_FDS

// Deadline sweep, then event wait or short sleep.
static void sched_idle(void) {
  SCHED_LOCK();

  int64_t now  = sched_now_ms();
  int64_t next = 0;
  for (int i = 0; i < SCHED_NTASKS; i++) {
    sched_task_t *t = SCHED_TASK(i);
    if (t->state != TASK_WAITING) continue;
    if (t->deadline > 0) {
      if (t->deadline <= now) sched_wake_task(t);
      else if (!next || t->deadline < next) next = t->deadline;
    }
  }

#if SCHED_HAVE_EVENTS
#if SCHED_HAVE_ALARM
  int resweep = 0;
  if (next && sched.alarm_at != next) {
    sched.alarm_at = next;
    if (!hardware_alarm_set_target((unsigned int)sched_alarm,
                                   from_us_since_boot((uint64_t)next * 1000))) {
      sched.alarm_at = 0;  // already due; sweep again now
      resweep        = 1;
    }
  }
#endif
  SCHED_UNLOCK();
  if (!resweep) __wfe();
#else
  int64_t delay = 1;
  if (next) {
    delay = next - now;
    if (delay < 0) delay = 0;
    if (delay > 10) delay = 10;
  }
  SCHED_UNLOCK();
  {
    struct timespec ts;
    ts.tv_sec  = (time_t)(delay / 1000);
    ts.tv_nsec = (long)(delay % 1000) * 1000000L;
    nanosleep(&ts, NULL);
  }
#endif
}

#endif  // SCHED_HAVE_FDS

sched_task_t *sched_create(sched_setup_fn setup, sched_loop_fn loop, void *udata) {
  if (!setup && !loop) return NULL;
#if SCHED_HAVE_SPINLOCK
  if (!sched_spinlock) return NULL;
#endif

#if SCHED_DYNAMIC_TASK
  sched_task_t *task = calloc(1, sizeof(*task));
  if (!task) return NULL;
  task->fn    = loop;
  task->udata = udata;
  task->state = TASK_RUNNABLE;
#else
  // Slot owned here while setup runs; claim and alloc skip RUNNING.
  SCHED_LOCK();
  sched_task_t *task = NULL;
  for (int n = 0; n < SCHED_TASK_LIMIT; n++) {
    sched_task_t *t = &sched_table[(sched.alloc + n) % SCHED_TASK_LIMIT];
    if (t->state == TASK_FREE && t->references == 0) {
      sched.alloc = (sched.alloc + n + 1) % SCHED_TASK_LIMIT;
      t->state    = TASK_RUNNING;
      t->fn       = loop;
      t->udata    = udata;
      t->deadline = 0;
      sched.live++;
      task = t;
      break;
    }
  }
  SCHED_UNLOCK();
  if (!task) return NULL;
#endif

  int rc = SCHED_YIELD;
  if (setup) {
    sched_task_t *saved = sched_current_task;
    sched_current_task  = task;
    rc                  = setup(sched_now_ms(), task);
    sched_current_task  = saved;
    if (rc < 0) {
#if SCHED_DYNAMIC_TASK
#if SCHED_HAVE_FDS
      free(task->fds);
#endif
      free(task);
#else
      SCHED_LOCK();
      task->state = TASK_FREE;
      sched.live--;
      SCHED_UNLOCK();
#endif
      return NULL;
    }
  }

  SCHED_LOCK();
#if SCHED_DYNAMIC_TASK
#if SCHED_HAVE_FDS
  if (sched_ensure() < 0) {
    SCHED_UNLOCK();
    free(task->fds);
    free(task);
    return NULL;
  }
#endif
  if (sched.ntasks == sched.cap) {
    int         cap   = sched.cap ? sched.cap * 2 : 16;
    sched_task_t **tasks = realloc(sched.tasks, (size_t)cap * sizeof(*tasks));
    if (!tasks) {
      SCHED_UNLOCK();
#if SCHED_HAVE_FDS
      free(task->fds);
#endif
      free(task);
      return NULL;
    }
    sched.tasks = tasks;
    sched.cap   = cap;
  }
  sched.tasks[sched.ntasks++] = task;
  sched.live++;
#endif

  if (!loop || rc != SCHED_YIELD) {
    sched_mark_free(task);
  } else {
    int park    = SCHED_PARKED(task);
    task->state = park ? TASK_WAITING : TASK_RUNNABLE;
    sched_wake();
  }
  SCHED_UNLOCK();

  return task;
}

int sched_remove(sched_task_t *task) {
  if (!task) return 1;

  SCHED_LOCK();
  if (task->state == TASK_FREE) {
    SCHED_UNLOCK();
    return 1;
  }
  if (task->state == TASK_RUNNING || task->state == TASK_KILLED) {
    task->state = TASK_KILLED;
    SCHED_UNLOCK();
    return 0;
  }
  sched_mark_free(task);
  SCHED_UNLOCK();
  return 0;
}

#if SCHED_HAVE_FDS
int sched_watch(int *fds) {
  sched_task_t *task = sched_current_task;
  if (!task) return -1;

  int count = fds ? fds[0] : 0;
  if (count < 0) return -1;

  int *copy = NULL;
  int  kept = 0;
  if (count > 0) {
    copy = calloc((size_t)count, sizeof(int));
    if (!copy) return -1;
    for (int i = 0; i < count; i++) {
      if (fds[i + 1] < 0) continue;
      copy[kept++] = fds[i + 1];
    }
    if (!kept) {
      free(copy);
      copy = NULL;
    }
  }

  SCHED_LOCK();
  free(task->fds);
  task->fds      = copy;
  task->nfds     = kept;
  task->deadline = 0;
  sched_wake();
  SCHED_UNLOCK();
  return 0;
}
#endif

int sched_sleep(int64_t ms) {
  if (ms < 0) return SCHED_ERROR;
  sched_task_t *task = sched_current_task;
  if (!task) return SCHED_ERROR;

  SCHED_LOCK();
  if (task->state != TASK_KILLED) {
#if SCHED_HAVE_FDS
    task->nfds = 0;
#endif
    task->deadline = sched_now_ms() + ms;
  }
  sched_wake();
  SCHED_UNLOCK();

  return SCHED_YIELD;
}

#if SCHED_DYNAMIC_TASK
// Free everything; lock held, no threads and no live tasks.
static void sched_cleanup(void) {
  for (int i = 0; i < sched.ntasks; i++) {
#if SCHED_HAVE_FDS
    free(sched.tasks[i]->fds);
#endif
    free(sched.tasks[i]);
  }
  free(sched.tasks);
#if SCHED_HAVE_FDS
  free(sched_pfd_owners);
  sched_pfd_owners = NULL;
  sched_pfds       = NULL;
  sched_pfds_cap   = 0;
  if (sched.wake[0] >= 0) close(sched.wake[0]);
  if (sched.wake[1] >= 0) close(sched.wake[1]);
  sched = (struct sched_state){ .wake = {-1, -1} };
#else
  sched = (struct sched_state){ 0 };
#endif
}
#endif

int sched_main(void) {
#if SCHED_HAVE_SPINLOCK
  if (!sched_spinlock) return -1;
#endif
  SCHED_LOCK();
#if SCHED_HAVE_FDS
  if (sched_ensure() < 0) {
    SCHED_UNLOCK();
    return -1;
  }
#endif
#if SCHED_DYNAMIC_TASK
  sched.threads++;
#endif

  for (;;) {
    sched_task_t *task = sched_claim();
    if (task) {
      SCHED_UNLOCK();

      sched_current_task = task;
      int rc             = task->fn(sched_now_ms(), task);
      sched_current_task = NULL;

      SCHED_LOCK();
      if (task->state == TASK_KILLED || rc != SCHED_YIELD) {
        sched_mark_free(task);
      } else {
        int park    = SCHED_PARKED(task);
        task->state = park ? TASK_WAITING : TASK_RUNNABLE;
        sched_wake();
      }
      continue;
    }

    if (sched.live == 0) break;

    SCHED_UNLOCK();
#if SCHED_HAVE_FDS
    sched_poll();
#else
    sched_idle();
#endif
    SCHED_LOCK();
  }

#if SCHED_DYNAMIC_TASK
  sched.threads--;
  if (sched.threads == 0)
    sched_cleanup();
  else
    sched_wake();
#elif SCHED_HAVE_ALARM
  // live == 0: slots are all FREE and reusable without a wipe.
  hardware_alarm_cancel((unsigned int)sched_alarm);
  sched.alarm_at = 0;
#endif
  SCHED_UNLOCK();
  return 0;
}
