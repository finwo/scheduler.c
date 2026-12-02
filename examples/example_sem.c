#include <stdio.h>
#include <stdlib.h>

#include "src/sched-sem.h"
#include "src/scheduler.h"

typedef struct {
  struct sched_sem sem;
  int              produced;
} ProducerCtx;

typedef struct {
  struct sched_sem *sem;
  int              *consumed;
} ConsumerCtx;

static int producer(int64_t ts, pt_task_t *task) {
  ProducerCtx *ctx = task->udata;
  (void)ts;

  ctx->produced++;
  sched_sem_signal(&ctx->sem, 1);
  printf("[producer] token %d\n", ctx->produced);

  if (ctx->produced >= 10) return SCHED_DONE;
  return sched_sleep(100);
}

static int consumer(int64_t ts, pt_task_t *task) {
  ConsumerCtx *ctx = task->udata;
  (void)ts;

  sched_sem_wait(ctx->sem);

  (*ctx->consumed)++;
  printf("[consumer] token %d\n", *ctx->consumed);

  if (*ctx->consumed >= 10) return SCHED_DONE;
  return SCHED_YIELD;
}

int main(void) {
  ProducerCtx producer_ctx = {.produced = 0};
  sched_sem_init(&producer_ctx.sem, 0);

  int         consumed     = 0;
  ConsumerCtx consumer_ctx = {.sem = &producer_ctx.sem, .consumed = &consumed};

  sched_create(producer, &producer_ctx);
  sched_create(consumer, &consumer_ctx);
  sched_main();
  sched_shutdown();
  return 0;
}
