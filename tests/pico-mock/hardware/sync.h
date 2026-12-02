#ifndef MOCK_HARDWARE_SYNC_H
#define MOCK_HARDWARE_SYNC_H

// Host mock of the rp2040 sync API. Spin locks are mutexes, __sev/__wfe
// emulate the sticky per-core event register, host threads act as cores.

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

#define SCHED_MAX_CORES 32

typedef struct spin_lock {
  pthread_mutex_t mutex;
} spin_lock_t;

int         spin_lock_claim_unused(bool required);
spin_lock_t *spin_lock_instance(int num);
uint32_t    spin_lock_blocking(spin_lock_t *lock);
void        spin_unlock(spin_lock_t *lock, uint32_t irq_flags);
unsigned int get_core_num(void);

void __sev(void);
void __wfe(void);

#endif
