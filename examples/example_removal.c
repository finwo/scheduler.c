#include <stdio.h>

#include "scheduler.h"

static sched_task_t *child_handle;

static void child(void *udata) {
  (void)udata;
  for (;;) {
    printf("child tick\n");
    sched_delay(100);
  }
}

static void parent(void *udata) {
  (void)udata;
  child_handle = sched_spawn(child, NULL);
  printf("parent spawned child\n");
  sched_delay(350);
  printf("parent removes child\n");
  sched_remove(child_handle);
}

int main(void) {
  sched_init();
  sched_spawn(parent, NULL);
  return sched_main();
}
