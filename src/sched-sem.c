#include "sched-sem.h"

#include <stdlib.h>

#include "scheduler-internal.h"

void sched_sem_init(struct sched_sem *sem, int amount) {
#if SCHED_DYNAMIC_TASK
  sem->waiters    = NULL;
  sem->waiter_cap = 0;
#endif
  sem->value        = amount;
  sem->waiter_count = 0;
}

void sched_sem_signal(struct sched_sem *sem, int amount) {
  if (!sem || amount <= 0) return;

  SCHED_LOCK();
  sem->value += amount;
  for (int i = 0; i < sem->waiter_count; i++) {
    sched_task_t *task = sem->waiters[i];
    sched_wake_task(task);
    task->references--;
  }
  sched_wake();
#if SCHED_DYNAMIC_TASK
  free(sem->waiters);
  sem->waiters    = NULL;
  sem->waiter_cap = 0;
#endif
  sem->waiter_count = 0;
  SCHED_UNLOCK();
}

int sched_sem_consume(struct sched_sem *sem, int amount) {
  if (!sem || amount <= 0) return 0;

  SCHED_LOCK();
  if (sem->value > 0) {
    int taken = amount < sem->value ? amount : sem->value;
    sem->value -= taken;
    SCHED_UNLOCK();
    return taken;
  }

  sched_task_t *task = sched_current_task;
  if (!task || task->state != TASK_RUNNING) {
    SCHED_UNLOCK();
    return 0;
  }

#if SCHED_DYNAMIC_TASK
  if (sem->waiter_count == sem->waiter_cap) {
    int         cap     = sem->waiter_cap ? sem->waiter_cap * 2 : 8;
    sched_task_t **waiters = realloc(sem->waiters, (size_t)cap * sizeof(*waiters));
    if (!waiters) {
      SCHED_UNLOCK();
      return 0;
    }
    sem->waiters    = waiters;
    sem->waiter_cap = cap;
  }
#else
  if (sem->waiter_count == SCHED_SEM_WAITERS) {
    SCHED_UNLOCK();
    return 0;
  }
#endif
  sem->waiters[sem->waiter_count++] = task;

  task->references++;
  task->deadline = -1;
  SCHED_UNLOCK();

  return 0;
}
