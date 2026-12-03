#include <stdio.h>

#include "scheduler.h"
#include "sched-sem.h"

struct ctx {
  struct sched_sem sem;
  int              count;
  int              want;
};

static void consumer(void *udata) {
  struct ctx *ctx = udata;
  while (ctx->count < ctx->want) {
    sched_sem_await(&ctx->sem);
    ctx->count++;
    printf("consumer: %d/%d\n", ctx->count, ctx->want);
  }
}

static void producer(void *udata) {
  struct ctx *ctx = udata;
  for (int i = 0; i < ctx->want; i++) {
    sched_delay(100);
    sched_sem_signal(&ctx->sem, 1);
  }
}

int main(void) {
  struct ctx ctx = {.count = 0, .want = 5};

  sched_init();
  sched_sem_init(&ctx.sem, 0);
  sched_spawn(consumer, &ctx);
  sched_spawn(producer, &ctx);
  return sched_main();
}
