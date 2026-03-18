#ifndef __FINWO_SCHEDULER_H__
#define __FINWO_SCHEDULER_H__

#include <stdint.h>
#include <sys/select.h>

#define SCHED_RUNNING 0
#define SCHED_DONE    1
#define SCHED_ERROR   2

typedef struct pt_task pt_task_t;

typedef int (*pt_task_fn)(int64_t timestamp, pt_task_t *task);

struct pt_task {
  struct pt_task *next;
  pt_task_fn      func;
  void           *udata;
  char            is_active;
  int             maxfd;
};

pt_task_t *sched_create(pt_task_fn fn, void *udata);
int        sched_remove(pt_task_t *task);
int        sched_main(void);
int        sched_has_data(int *in_fds);

#endif  // __FINWO_SCHEDULER_H__
