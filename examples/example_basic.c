#include <stdio.h>

#include "scheduler.h"

static void greet(void *udata) {
  (void)udata;
  printf("Hello, world!\n");
}

int main(void) {
  sched_init();
  sched_spawn(greet, NULL);
  return sched_main();
}
