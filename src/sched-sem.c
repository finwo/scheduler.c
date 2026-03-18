#include "sched-sem.h"

void sched_sem_init(struct sched_sem *sem, int amount) {
  sem->value = amount;
}

void sched_sem_signal(struct sched_sem *sem, int amount) {
  sem->value += amount;
}

void sched_sem_consume(struct sched_sem *sem, int amount) {
  sem->value -= amount;
}
