#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "src/sched-sem.h"
#include "src/scheduler.h"

typedef struct {
  struct sched_sem sem;
  int              tokens_produced;
  int              tokens_consumed;
} ProducerCtx;

typedef struct {
  struct sched_sem *sem;
  int              *tokens_consumed;
} ConsumerCtx;

static int producer(int64_t ts, pt_task_t *task) {
  ProducerCtx *ctx = task->udata;
  (void)ts;

  sched_sem_signal(&ctx->sem, 1);
  ctx->tokens_produced++;

  if (ctx->tokens_produced >= 10) {
    printf("Producer done (produced %d tokens)\n", ctx->tokens_produced);
    return SCHED_DONE;
  }
  return SCHED_RUNNING;
}

static int consumer(int64_t ts, pt_task_t *task) {
  ConsumerCtx *ctx = task->udata;
  (void)ts;

  sched_sem_wait(ctx->sem);
  (*ctx->tokens_consumed)++;

  if (*ctx->tokens_consumed >= 10) {
    printf("Consumer done (consumed %d tokens)\n", *ctx->tokens_consumed);
    return SCHED_DONE;
  }
  return SCHED_RUNNING;
}

int main(void) {
  ProducerCtx producer_ctx    = {.sem = {.value = 0}, .tokens_produced = 0};
  int         tokens_consumed = 0;
  ConsumerCtx consumer_ctx    = {.sem = &producer_ctx.sem, .tokens_consumed = &tokens_consumed};

  sched_create(producer, &producer_ctx);
  sched_create(consumer, &consumer_ctx);
  sched_main();

  return 0;
}
