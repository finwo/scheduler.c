#ifndef __FINWO_SCHEDULER_SEM_H__
#define __FINWO_SCHEDULER_SEM_H__

struct sched_sem {
  int value;
};

void sched_sem_init(struct sched_sem *sem, int amount);
void sched_sem_signal(struct sched_sem *sem, int amount);
void sched_sem_consume(struct sched_sem *sem, int amount);

#define sched_sem_wait(sem)                      \
  do {                                           \
    if ((sem)->value <= 0) return SCHED_RUNNING; \
  } while (0)

#endif  // __FINWO_SCHEDULER_SEM_H__
