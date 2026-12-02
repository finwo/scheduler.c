// rp2040 hardware mocks for the test suite. Threads act as cores; the
// alarm callback runs on a dedicated thread, like the alarm IRQ.

#include "hardware/sync.h"
#include "hardware/timer.h"

#include <pthread.h>
#include <time.h>

// ---- spin locks ----

#define MOCK_SPIN_LOCKS 4

static spin_lock_t        mock_locks[MOCK_SPIN_LOCKS];
static unsigned           mock_locks_init;
static pthread_mutex_t    claim_mtx = PTHREAD_MUTEX_INITIALIZER;
static unsigned           lock_mask;

int spin_lock_claim_unused(bool required) {
  (void)required;
  pthread_mutex_lock(&claim_mtx);
  if (!mock_locks_init) {
    for (int i = 0; i < MOCK_SPIN_LOCKS; i++)
      pthread_mutex_init(&mock_locks[i].mutex, NULL);
    mock_locks_init = 1;
  }
  int n = -1;
  for (int i = 0; i < MOCK_SPIN_LOCKS; i++) {
    if (!(lock_mask & (1u << i))) {
      lock_mask |= 1u << i;
      n = i;
      break;
    }
  }
  pthread_mutex_unlock(&claim_mtx);
  return n;
}

spin_lock_t *spin_lock_instance(int num) { return &mock_locks[num]; }

uint32_t spin_lock_blocking(spin_lock_t *lock) {
  pthread_mutex_lock(&lock->mutex);
  return 0;
}

void spin_unlock(spin_lock_t *lock, uint32_t irq_flags) {
  (void)irq_flags;
  pthread_mutex_unlock(&lock->mutex);
}

// ---- core ids ----

static __thread int cached_core = -1;
static unsigned     mock_cores;

unsigned int get_core_num(void) {
  if (cached_core < 0) {
    pthread_mutex_lock(&claim_mtx);
    cached_core = (int)(mock_cores++ % SCHED_MAX_CORES);
    pthread_mutex_unlock(&claim_mtx);
  }
  return (unsigned int)cached_core;
}

// ---- event register ----

static pthread_mutex_t evt_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  evt_cv  = PTHREAD_COND_INITIALIZER;
static uint32_t        evt_flags = 0xFFFFFFFFu;

void __sev(void) {
  pthread_mutex_lock(&evt_mtx);
  evt_flags = 0xFFFFFFFFu;
  pthread_cond_broadcast(&evt_cv);
  pthread_mutex_unlock(&evt_mtx);
}

void __wfe(void) {
  uint32_t bit = 1u << (get_core_num() & 31u);
  pthread_mutex_lock(&evt_mtx);
  while (!(evt_flags & bit)) pthread_cond_wait(&evt_cv, &evt_mtx);
  evt_flags &= ~bit;
  pthread_mutex_unlock(&evt_mtx);
}

// ---- timer and alarm ----

static uint64_t mono_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}

uint64_t time_us_64(void) { return mono_us(); }

static pthread_mutex_t           alarm_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t            alarm_cv  = PTHREAD_COND_INITIALIZER;
static pthread_once_t            alarm_once = PTHREAD_ONCE_INIT;
static hardware_alarm_callback_t alarm_cb;
static uint64_t                  alarm_target;
static int                       alarm_armed;

static void *alarm_loop(void *arg) {
  (void)arg;
  for (;;) {
    pthread_mutex_lock(&alarm_mtx);
    while (!alarm_armed) pthread_cond_wait(&alarm_cv, &alarm_mtx);
    while (alarm_armed) {
      uint64_t now = mono_us();
      if (now >= alarm_target) break;
      struct timespec rt;
      clock_gettime(CLOCK_REALTIME, &rt);
      uint64_t add = alarm_target - now;
      rt.tv_sec  += (time_t)(add / 1000000ull);
      rt.tv_nsec += (long)(add % 1000000ull) * 1000L;
      if (rt.tv_nsec >= 1000000000L) { rt.tv_sec++; rt.tv_nsec -= 1000000000L; }
      pthread_cond_timedwait(&alarm_cv, &alarm_mtx, &rt);
    }
    if (alarm_armed) {
      alarm_armed = 0;
      hardware_alarm_callback_t cb = alarm_cb;
      pthread_mutex_unlock(&alarm_mtx);
      if (cb) cb(0);
    } else {
      pthread_mutex_unlock(&alarm_mtx);
    }
  }
  return NULL;
}

static void alarm_start(void) {
  pthread_t thr;
  pthread_create(&thr, NULL, alarm_loop, NULL);
  pthread_detach(thr);
}

int hardware_alarm_claim_unused(bool required) {
  (void)required;
  pthread_once(&alarm_once, alarm_start);
  return 0;
}

void hardware_alarm_set_callback(unsigned int alarm_num,
                                 hardware_alarm_callback_t callback) {
  (void)alarm_num;
  pthread_mutex_lock(&alarm_mtx);
  alarm_cb = callback;
  pthread_mutex_unlock(&alarm_mtx);
}

bool hardware_alarm_set_target(unsigned int alarm_num, absolute_time_t target) {
  (void)alarm_num;
  pthread_mutex_lock(&alarm_mtx);
  alarm_target = to_us_since_boot(target);
  int past     = alarm_target <= mono_us();
  alarm_armed  = 1;
  pthread_cond_broadcast(&alarm_cv);
  pthread_mutex_unlock(&alarm_mtx);
  return !past;
}

void hardware_alarm_cancel(unsigned int alarm_num) {
  (void)alarm_num;
  pthread_mutex_lock(&alarm_mtx);
  alarm_armed = 0;
  pthread_cond_broadcast(&alarm_cv);
  pthread_mutex_unlock(&alarm_mtx);
}
