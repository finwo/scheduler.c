#ifndef __FINWO_SCHEDULER_SEM_H__
#define __FINWO_SCHEDULER_SEM_H__

#include "scheduler.h"

// Optional bolt-on: include only when semaphores are wanted. The core
// scheduler does not know this type exists. Waiting tasks poll the value;
// no waiter list is kept.
struct sched_sem {
  int value;
};

void sched_sem_init(struct sched_sem *sem, int amount);
void sched_sem_signal(struct sched_sem *sem, int amount);

// Take one unit, parking the task while empty. 0 on success, -1 outside a
// task.
int sched_sem_await(struct sched_sem *sem);

#endif  // __FINWO_SCHEDULER_SEM_H__
