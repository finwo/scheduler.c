#include <stdio.h>
#include <stdlib.h>

#include "src/scheduler.h"

static int greet(int64_t ts, pt_task_t *task) {
  (void)ts;
  (void)task;
  printf("Hello, world!\n");
  return SCHED_DONE;
}

int main(void) {
  sched_create(greet, NULL);
  sched_main();
  return 0;
}
