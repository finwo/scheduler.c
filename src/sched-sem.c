#include "sched-sem.h"

#include "scheduler-internal.h"

void sched_sem_init(struct sched_sem *sem, int amount) {
  sem->value = amount;
}

void sched_sem_signal(struct sched_sem *sem, int amount) {
  if (!sem || amount <= 0) return;

  SCHED_LOCK();
  sem->value += amount;
  sched_wake();
  SCHED_UNLOCK();
}

// Called by the scheduler with the lock held.
static bool sem_ready(void *ctx) {
  return ((struct sched_sem *)ctx)->value > 0;
}

int sched_sem_await(struct sched_sem *sem) {
  if (!sem) return -1;

  for (;;) {
    SCHED_LOCK();
    if (sem->value > 0) {
      sem->value--;
      SCHED_UNLOCK();
      return 0;
    }
    SCHED_UNLOCK();

    struct sched_wait wait;
    wait.ready        = sem_ready;
    wait.value.ctx    = sem;
    if (sched_await(&wait) < 0) return -1;
  }
}
