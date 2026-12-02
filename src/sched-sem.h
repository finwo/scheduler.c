#ifndef __FINWO_SCHEDULER_SEM_H__
#define __FINWO_SCHEDULER_SEM_H__

#include "scheduler.h"

// Optional bolt-on: include only when semaphores are wanted. The core
// scheduler does not know this type exists.
#ifndef SCHED_SEM_WAITERS
#define SCHED_SEM_WAITERS 2
#endif

struct sched_sem {
  int value;
  int waiter_count;
#if SCHED_DYNAMIC_TASK
  sched_task_t **waiters;
  int            waiter_cap;
#else
  // Fixed slots. Full means consume returns 0 without parking.
  sched_task_t *waiters[SCHED_SEM_WAITERS];
#endif
};

void sched_sem_init(struct sched_sem *sem, int amount);
void sched_sem_signal(struct sched_sem *sem, int amount);

// Take up to amount units; parks the current task as a waiter when the
// semaphore is empty. Returns the number of units taken (0 = wait).
int sched_sem_consume(struct sched_sem *sem, int amount);

#define sched_sem_wait(sem)                                   \
  do {                                                        \
    if (sched_sem_consume((sem), 1) == 0) return SCHED_YIELD; \
  } while (0)

#endif  // __FINWO_SCHEDULER_SEM_H__
