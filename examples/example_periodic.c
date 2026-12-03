#include <stdio.h>

#include "scheduler.h"

static void ticker(void *udata) {
  (void)udata;
  for (int i = 0; i < 5; i++) {
    printf("tick %lld\n", (long long)sched_now_ms());
    sched_delay(1000);
  }
}

int main(void) {
  sched_init();
  sched_spawn(ticker, NULL);
  return sched_main();
}
