#ifndef __FINWO_SCHEDULER_CONTEXT_H__
#define __FINWO_SCHEDULER_CONTEXT_H__

#include <stdint.h>

#include "scheduler.h"

// Save callee-saved registers and SP to *from_sp, switch to to_sp and
// resume there. Returns when someone switches back to this context.
void sched_ctx_swap(uintptr_t *from_sp, uintptr_t to_sp);

// Build the initial frame for fn(udata) at the top of a stack. Returns the
// stack pointer to start the task with.
uintptr_t sched_ctx_init(uintptr_t top, sched_task_fn fn, void *udata);

// Never returns; the trampoline calls it when an entry function returns.
void sched_task_exit(void);

#endif  // __FINWO_SCHEDULER_CONTEXT_H__
