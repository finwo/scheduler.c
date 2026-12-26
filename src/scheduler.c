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

#if SCHED_IDLE_NANOSLEEP
#include <time.h>
#endif

#include "scheduler-context.h"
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

#if SCHED_HAVE_TLS
SCHED_TLS struct sched_ctx sched_ctx_slot;
#else
struct sched_ctx sched_ctx_slot[SCHED_MAX_CORES];
#endif

#if SCHED_HAVE_FDS
// Per-thread poll buffers, reused across rounds. Owners sit before the
// pollfd array in the same allocation.
static SCHED_TLS struct pollfd  *sched_pfds;
static SCHED_TLS sched_task_t **sched_pfd_owners;
static SCHED_TLS int             sched_pfds_cap;

#if SCHED_PTHREAD
static pthread_key_t  sched_pfd_key;
static pthread_once_t sched_pfd_once = PTHREAD_ONCE_INIT;

static void sched_pfd_free(void *buf) {
  if (!buf) return;
  if (sched_pfd_owners == buf) {
    sched_pfd_owners = NULL;
    sched_pfds       = NULL;
    sched_pfds_cap   = 0;
  }
  free(buf);
}

static void sched_pfd_key_init(void) {
  pthread_key_create(&sched_pfd_key, sched_pfd_free);
}
#endif

// Grow the per-thread poll buffer, keeping the first cnt pollfds.
static int sched_pfds_reserve(int need, int cnt) {
  if (need <= sched_pfds_cap) return 0;
  int old = sched_pfds_cap;
  int cap = old ? old : 16;
  while (cap < need) cap *= 2;
  size_t bytes = (size_t)cap * (sizeof(*sched_pfd_owners) + sizeof(*sched_pfds));
  sched_task_t **owners = realloc(sched_pfd_owners, bytes);
  if (!owners) return -1;
  struct pollfd *pfds = (struct pollfd *)(owners + cap);
  memmove(pfds, owners + old, (size_t)cnt * sizeof(*pfds));
  sched_pfd_owners = owners;
  sched_pfds       = pfds;
  sched_pfds_cap   = cap;
#if SCHED_PTHREAD
  pthread_once(&sched_pfd_once, sched_pfd_key_init);
  pthread_setspecific(sched_pfd_key, owners);
#endif
  return 0;
}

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

#if SCHED_HAVE_ALARM
static int sched_alarm = -1;

// Alarm IRQ context; no locking.
static void sched_alarm_cb(unsigned int alarm_num) {
  (void)alarm_num;
  sched.alarm_at = 0;
  __sev();
}
#endif

#if SCHED_IDLE_COND
static pthread_cond_t sched_cond = PTHREAD_COND_INITIALIZER;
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
  if (!sched_spinlock) {
    sched_spinlock = spin_lock_instance(spin_lock_claim_unused(true));
  }
#endif
#if SCHED_HAVE_ALARM
  if (sched_alarm < 0) {
    sched_alarm = hardware_alarm_claim_unused(true);
    hardware_alarm_set_callback((unsigned int)sched_alarm, sched_alarm_cb);
  }
#endif
}

// Wake idle pollers, event waiters or blocked scheduler threads. One byte
// per blocked poller, so no wake can be swallowed by another poller.
void sched_wake(void) {
#if SCHED_IDLE_POLL
  if (!sched.idle) return;
  char c = 1;
  for (int i = 0; i < sched.idle; i++) {
    if (write(sched.wake[1], &c, 1) < 0) break;
  }
#elif SCHED_IDLE_WFE
  __sev();
#elif SCHED_IDLE_COND
  pthread_cond_broadcast(&sched_cond);
#endif
}

// lock held: allocate a task slot
static sched_task_t *sched_alloc(void) {
#if SCHED_DYNAMIC_TASK
  struct sched_arena *arena = NULL;
  for (int i = 0; i < sched.narenas; i++) {
    if (sched.arenas[i]->used != ~(uint64_t)0) {
      arena = sched.arenas[i];
      break;
    }
  }
  if (!arena) {
    if (sched.narenas == sched.cap) {
      int                 cap  = sched.cap ? sched.cap * 2 : 8;
      struct sched_arena **list = realloc(sched.arenas, (size_t)cap * sizeof(*list));
      if (!list) return NULL;
      sched.arenas = list;
      sched.cap    = cap;
    }
    arena = malloc(sizeof(*arena));
    if (!arena) return NULL;
    arena->used                   = 0;
    sched.arenas[sched.narenas++] = arena;
  }
  int          bit  = __builtin_ctzll(~arena->used);
  sched_task_t *task = &arena->task[bit];
  arena->used |= (uint64_t)1 << bit;
  memset(task, 0, sizeof(*task));
  return task;
#else
  for (int i = 0; i < SCHED_TASK_LIMIT; i++) {
    int idx = (sched.alloc + i) % SCHED_TASK_LIMIT;
    if (sched.tasks[idx].wait.ready == SCHED_WAIT_FREE &&
        sched.tasks[idx].refs == 0) {
      sched.alloc = (idx + 1) % SCHED_TASK_LIMIT;
      return &sched.tasks[idx];
    }
  }
  return NULL;
#endif
}

// lock held: free the task slot; keeps one empty arena
static void sched_drop(sched_task_t *task) {
#if SCHED_DYNAMIC_TASK
  for (int i = 0; i < sched.narenas; i++) {
    struct sched_arena *arena = sched.arenas[i];
    if ((uintptr_t)task - (uintptr_t)arena >= sizeof(*arena)) continue;
    int bit = (int)(task - arena->task);
    arena->used &= ~((uint64_t)1 << bit);
    if (!arena->used) {
      for (int j = 0; j < sched.narenas; j++) {
        if (j == i || sched.arenas[j]->used) continue;
        free(arena);
        sched.arenas[i] = sched.arenas[--sched.narenas];
        break;
      }
    }
    return;
  }
#else
  (void)task;
#endif
}

// lock held: free a retired task
static void sched_release(sched_task_t *task) {
  free(task->stack);
  task->stack      = NULL;
  task->wait.ready = SCHED_WAIT_FREE;
  task->wait.value.ctx = NULL;
  sched.live--;
  if (task->refs == 0) sched_drop(task);
  sched_wake();
}

#if SCHED_DYNAMIC_TASK
// lock held: task in slot base + bit when runnable, advancing the cursor
static sched_task_t *sched_take(struct sched_arena *arena, int base, int bit, int total) {
  sched_task_t *t = &arena->task[bit];
  if (t->wait.ready != SCHED_WAIT_RUNNABLE) return NULL;
  int slot  = base + bit;
  sched.rr  = slot + 1 < total ? slot + 1 : 0;
  return t;
}
#endif

// lock held: next runnable task
static sched_task_t *sched_claim(void) {
  int total = SCHED_NTASKS;
  int start = sched.rr < total ? sched.rr : 0;
#if SCHED_DYNAMIC_TASK
  for (int pass = 0; pass < 2; pass++) {
    int from = pass ? 0 : start;
    int to   = pass ? start : total;
    for (int a = from / SCHED_ARENA_BITS; a * SCHED_ARENA_BITS < to; a++) {
      struct sched_arena *arena = sched.arenas[a];
      int                 base  = a * SCHED_ARENA_BITS;
      int                 off   = from > base ? from - base : 0;
      int                 lim   = to - base < SCHED_ARENA_BITS ? to - base : SCHED_ARENA_BITS;
      uint64_t            used  = arena->used >> off;
      uint64_t            all   = ~(uint64_t)0 >> off;
      if (lim < SCHED_ARENA_BITS) {
        uint64_t below = ((uint64_t)1 << lim) - 1;
        used &= below;
        all &= below;
      }

      sched_task_t *t;
      if (used == all) {
        for (int bit = off; bit < lim; bit++) {
          t = sched_take(arena, base, bit, total);
          if (t) return t;
        }
        continue;
      }
      while (used) {
        t = sched_take(arena, base, off + __builtin_ctzll(used), total);
        if (t) return t;
        used &= used - 1;
      }
    }
  }
  return NULL;
#else
  int idx = start;
  for (int i = 0; i < total; i++) {
    sched_task_t *t = &sched.tasks[idx];
    if (t->wait.ready == SCHED_WAIT_RUNNABLE) {
      sched.rr = idx + 1 < total ? idx + 1 : 0;
      return t;
    }
    if (++idx == total) idx = 0;
  }
  return NULL;
#endif
}

#if !SCHED_HAVE_FDS
// lock held
static int64_t sched_next_deadline(void) {
  int64_t next = 0;
  SCHED_FOREACH_TASK(t) {
    if (t->wait.ready != SCHED_WAIT_DELAY) continue;
    int64_t d = t->wait.value.deadline;
    if (d > 0 && (!next || d < next)) next = d;
  }
  return next;
}
#endif

// lock held: make every satisfied waiter runnable; 1 if any task is
static int sched_promote(void) {
  int64_t now = sched_now_ms();
  int     any = 0;
  SCHED_FOREACH_TASK(t) {
    uintptr_t r = (uintptr_t)t->wait.ready;
    if (r == (uintptr_t)SCHED_WAIT_RUNNABLE) {
      any = 1;
    } else if (r >= SCHED_WAIT_BORDER) {
      if (t->wait.ready(t->wait.value.ctx)) {
        t->wait.ready = SCHED_WAIT_RUNNABLE;
        any           = 1;
      }
    } else if (r == (uintptr_t)SCHED_WAIT_DELAY && now >= t->wait.value.deadline) {
      t->wait.ready = SCHED_WAIT_RUNNABLE;
      any           = 1;
    }
  }
  return any;
}

// Block the current task until its wait condition is met. The lock stays
// held across the switch, so the state only becomes visible once the task is
// off its stack; the scheduler resumes holding it.
static void sched_park(struct sched_wait wait) {
  struct sched_ctx *ctx = sched_self();
  sched_task_t     *t   = ctx->task;

  SCHED_LOCK();
  if (t->wait.ready != SCHED_WAIT_KILLED) t->wait = wait;
  sched_ctx_swap(&t->sp, ctx->sched_sp);
}

void sched_task_exit(void) {
  struct sched_ctx *ctx = sched_self();
  sched_task_t     *t   = ctx->task;

  SCHED_LOCK();
  t->wait.ready = SCHED_WAIT_FREE;
  sched_ctx_swap(&t->sp, ctx->sched_sp);
  for (;;) {
  }
}

int sched_await(struct sched_wait *wait) {
  if (!sched_self()->task) return -1;
  sched_park(*wait);
  return 0;
}

sched_task_t *sched_create(sched_task_fn entry, const struct sched_opts *opts) {
  if (!entry) return NULL;
#if SCHED_HAVE_SPINLOCK
  if (!sched_spinlock) return NULL;
#endif

  size_t size = opts ? opts->stack_size : 0;
  if (!size) size = SCHED_STACK_SIZE_DEFAULT;
  if (size < 128) size = 128;
  size = (size + 15) & ~(size_t)15;

  void *stack = malloc(size);
  if (!stack) return NULL;

  SCHED_LOCK();
  sched_task_t *task = sched_alloc();
  if (!task) {
    SCHED_UNLOCK();
    free(stack);
    return NULL;
  }
  task->stack          = stack;
  task->wait.ready     = SCHED_WAIT_RUNNABLE;
  task->wait.value.ctx = NULL;
  task->sp = sched_ctx_init((uintptr_t)stack + size, entry,
                            opts ? opts->udata : NULL);
  sched.live++;
  sched_wake();
  SCHED_UNLOCK();

  return task;
}

sched_task_t *sched_spawn(sched_task_fn entry, void *udata) {
  struct sched_opts opts;
  opts.stack_size = 0;
  opts.udata      = udata;
  return sched_create(entry, &opts);
}

int sched_remove(sched_task_t *task) {
  if (!task) return 1;

  SCHED_LOCK();
  if (task->wait.ready == SCHED_WAIT_FREE) {
    SCHED_UNLOCK();
    return 1;
  }
  if (task->wait.ready == SCHED_WAIT_RUNNING) {
    task->wait.ready = SCHED_WAIT_KILLED;
    SCHED_UNLOCK();
    return 0;
  }
  sched_release(task);
  SCHED_UNLOCK();
  return 0;
}

// Called with the lock held.
static bool sched_join_ready(void *ctx) {
  return ((sched_task_t *)ctx)->wait.ready == SCHED_WAIT_FREE;
}

int sched_join(sched_task_t *task) {
  struct sched_ctx *ctx = sched_self();
  if (!task || !ctx->task || task == ctx->task) return -1;

  SCHED_LOCK();
  if (task->wait.ready == SCHED_WAIT_FREE) {
    SCHED_UNLOCK();
    return 0;
  }
  task->refs++;
  SCHED_UNLOCK();

  for (;;) {
    struct sched_wait wait;
    wait.ready     = sched_join_ready;
    wait.value.ctx = task;
    sched_park(wait);

    SCHED_LOCK();
    int done = task->wait.ready == SCHED_WAIT_FREE;
    SCHED_UNLOCK();
    if (done) break;
  }

  SCHED_LOCK();
  task->refs--;
  if (task->refs == 0) sched_drop(task);
  SCHED_UNLOCK();
  return 0;
}

void sched_cede(void) {
  struct sched_ctx *ctx = sched_self();
  sched_task_t     *t   = ctx->task;

  if (!t) return;
  SCHED_LOCK();
  if (t->wait.ready != SCHED_WAIT_KILLED) t->wait.ready = SCHED_WAIT_RUNNABLE;
  sched_ctx_swap(&t->sp, ctx->sched_sp);
}

int sched_delay(int64_t ms) {
  if (!sched_self()->task) return -1;
  if (ms < 0) ms = 0;

  struct sched_wait wait;
  wait.ready          = SCHED_WAIT_DELAY;
  wait.value.deadline = sched_now_ms() + ms;
  sched_park(wait);
  return 0;
}

#if SCHED_HAVE_FDS
int sched_fd_set_await(struct pollfd *pfds, int n, int timeout_ms) {
  if (!sched_self()->task || !pfds || n <= 0) return -1;

  struct sched_fd_set set;
  set.pfds     = pfds;
  set.n        = n;
  set.deadline = timeout_ms < 0 ? 0 : sched_now_ms() + timeout_ms;

  struct sched_wait wait;
  wait.ready       = SCHED_WAIT_FD;
  wait.value.fdset = &set;
  sched_park(wait);

  int cnt = 0;
  for (int i = 0; i < n; i++) cnt += pfds[i].revents != 0;
  return cnt;
}

int sched_fd_await(int fd, short events) {
  if (fd < 0) return -1;

  struct pollfd pfd;
  pfd.fd      = fd;
  pfd.events  = events;
  pfd.revents = 0;
  return sched_fd_set_await(&pfd, 1, -1) < 0 ? -1 : 0;
}
#endif

#if SCHED_IDLE_POLL
// Blocking poll over unarmed sets and the nearest deadline.
static void sched_idle(void) {
  SCHED_LOCK();

  if (sched.live == 0 || sched_promote()) {
    SCHED_UNLOCK();
    return;
  }

  if (sched_pfds_reserve(1, 0) < 0) {
    SCHED_UNLOCK();
    return;
  }

  int                 cnt = 0;
  sched_pfds[cnt].fd      = sched.wake[0];
  sched_pfds[cnt].events  = POLLIN;
  sched_pfds[cnt].revents = 0;
  sched_pfd_owners[cnt]   = NULL;
  cnt++;

  // Same pass: an armed task stops counting for later rounds.
  int     full = 0;
  int64_t next = 0;
  SCHED_FOREACH_TASK(t) {
    int64_t d = 0;
    if (t->wait.ready == SCHED_WAIT_DELAY) d = t->wait.value.deadline;
    else if (t->wait.ready == SCHED_WAIT_FD) d = t->wait.value.fdset->deadline;
    if (d > 0 && (!next || d < next)) next = d;

    if (t->wait.ready != SCHED_WAIT_FD) continue;
    struct sched_fd_set *s = t->wait.value.fdset;
    if (full) continue;
    if (cnt + s->n > sched_pfds_cap && sched_pfds_reserve(cnt + s->n, cnt) < 0) {
      full = 1;
      continue;
    }
    for (int k = 0; k < s->n; k++) {
      sched_pfds[cnt].fd      = s->pfds[k].fd;
      sched_pfds[cnt].events  = s->pfds[k].events;
      sched_pfds[cnt].revents = 0;
      sched_pfd_owners[cnt]   = t;
      cnt++;
    }
    t->refs++;
    t->wait.ready = SCHED_WAIT_FD_ARMED;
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

  if (sched_pfds[0].revents) {
    char c;
    (void)read(sched.wake[0], &c, 1);
  }

  SCHED_LOCK();
  sched.idle--;

  int64_t now = sched_now_ms();
  for (int i = 1; i < cnt;) {
    sched_task_t *t = sched_pfd_owners[i];
    int           j = i + 1;
    while (j < cnt && sched_pfd_owners[j] == t) j++;

    if (t->wait.ready == SCHED_WAIT_FD_ARMED) {
      struct sched_fd_set *s   = t->wait.value.fdset;
      int                  hit = 0;
      for (int k = 0; k < s->n; k++) {
        s->pfds[k].revents = sched_pfds[i + k].revents;
        if (s->pfds[k].revents) hit = 1;
      }
      if (hit || (s->deadline && now >= s->deadline))
        t->wait.ready = SCHED_WAIT_RUNNABLE;
      else
        t->wait.ready = SCHED_WAIT_FD;
    }

    t->refs--;
    if (t->wait.ready == SCHED_WAIT_FREE && t->refs == 0) sched_drop(t);
    i = j;
  }
  sched_promote();
  SCHED_UNLOCK();
}
#endif

#if !SCHED_IDLE_POLL
// Deadline sweep, then wait or sleep until the next deadline.
static void sched_idle(void) {
  SCHED_LOCK();
  if (sched.live == 0 || sched_promote()) {
    SCHED_UNLOCK();
    return;
  }

#if SCHED_IDLE_WFE
  int64_t next = sched_next_deadline();
#if SCHED_HAVE_ALARM
  if (next && sched.alarm_at != next) {
    sched.alarm_at = next;
    if (!hardware_alarm_set_target((unsigned int)sched_alarm,
                                   from_us_since_boot((uint64_t)next * 1000))) {
      sched.alarm_at = 0;  // already due; sweep again now
      SCHED_UNLOCK();
      return;
    }
  }
#endif
  SCHED_UNLOCK();
  __wfe();
#elif SCHED_IDLE_COND
  int64_t next = sched_next_deadline();
  if (next) {
    int64_t remain = next - sched_now_ms();
    if (remain < 0) remain = 0;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct timespec ts;
    ts.tv_sec  = tv.tv_sec + (time_t)(remain / 1000);
    ts.tv_nsec = (long)tv.tv_usec * 1000L + (long)(remain % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&sched_cond, &sched_lock, &ts);
  } else {
    pthread_cond_wait(&sched_cond, &sched_lock);
  }
  sched_promote();
  SCHED_UNLOCK();
#elif SCHED_IDLE_NANOSLEEP
  int64_t next   = sched_next_deadline();
  int64_t remain = next ? next - sched_now_ms() : 1000;
  if (remain < 0) remain = 0;
  if (remain > 1000) remain = 1000;
  SCHED_UNLOCK();
  struct timespec ts;
  ts.tv_sec  = (time_t)(remain / 1000);
  ts.tv_nsec = (long)(remain % 1000) * 1000000L;
  nanosleep(&ts, NULL);
#endif
}
#endif

#if !SCHED_HAVE_SPINLOCK
// Free everything; lock held, no threads and no live tasks.
static void sched_cleanup(void) {
#if SCHED_HAVE_FDS
  free(sched_pfd_owners);
#if SCHED_PTHREAD
  pthread_once(&sched_pfd_once, sched_pfd_key_init);
  pthread_setspecific(sched_pfd_key, NULL);
#endif
  sched_pfd_owners = NULL;
  sched_pfds       = NULL;
  sched_pfds_cap   = 0;
  if (sched.wake[0] >= 0) close(sched.wake[0]);
  if (sched.wake[1] >= 0) close(sched.wake[1]);
  sched.wake[0] = -1;
  sched.wake[1] = -1;
  sched.idle    = 0;
#endif
#if SCHED_DYNAMIC_TASK
  for (int i = 0; i < sched.narenas; i++) free(sched.arenas[i]);
  free(sched.arenas);
  sched.arenas  = NULL;
  sched.narenas = 0;
  sched.cap     = 0;
#else
  for (int i = 0; i < SCHED_TASK_LIMIT; i++) {
    sched.tasks[i].wait.ready = SCHED_WAIT_FREE;
    sched.tasks[i].stack      = NULL;
  }
#endif
  sched.alloc   = 0;
  sched.rr      = 0;
  sched.live    = 0;
  sched.threads = 0;
}
#endif

int sched_main(void) {
#if SCHED_HAVE_SPINLOCK
  if (!sched_spinlock) return -1;
#endif
  struct sched_ctx *ctx = sched_self();
  if (ctx->task) return -1;

  SCHED_LOCK();
#if SCHED_HAVE_FDS
  if (sched_ensure() < 0) {
    SCHED_UNLOCK();
    return -1;
  }
#endif
#if !SCHED_HAVE_SPINLOCK
  sched.threads++;
#endif

  for (;;) {
    sched_task_t *task = sched_claim();
    if (task) {
      uintptr_t sp;

      task->wait.ready = SCHED_WAIT_RUNNING;
      ctx->task        = task;
      sp               = task->sp;
      SCHED_UNLOCK();

      sched_ctx_swap(&ctx->sched_sp, sp);

      // The task switched back holding the lock.
      ctx->task = NULL;
      if (task->sp < (uintptr_t)task->stack) {
        // Stack overflow.
#if !defined(NDEBUG) && defined(__has_builtin)
#if __has_builtin(__builtin_debugtrap)
        // Breakpoint embedded for an attached debugger.
        __builtin_debugtrap();
#endif
#endif
#if SCHED_HAVE_WFE && SCHED_HAVE_DEBUG
        // Attached host: keep the lock and park so it can inspect.
        if ((SCHED_DHCSR & SCHED_DHCSR_C_DEBUGEN) != 0) {
          for (;;) {
            __wfe();
          }
        }
#endif
#if SCHED_HAVE_WATCHDOG
        // No host: a reset stops both cores.
        watchdog_enable(1, true);
#endif
        // Intentional segfault; the spin covers cores that ignore it.
        volatile int *fault = (void *)0;
        *fault              = 0;
        for (;;) {
        }
      }
      if (task->wait.ready == SCHED_WAIT_FREE ||
          task->wait.ready == SCHED_WAIT_KILLED)
        sched_release(task);
      continue;
    }

    if (sched.live == 0) break;

    SCHED_UNLOCK();
    sched_idle();
    SCHED_LOCK();
  }

#if !SCHED_HAVE_SPINLOCK
  sched.threads--;
  if (sched.threads == 0) sched_cleanup();
#endif
  SCHED_UNLOCK();
  return 0;
}
