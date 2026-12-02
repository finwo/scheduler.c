#include <stdio.h>
#include <stdlib.h>

#include "src/scheduler.h"

typedef struct {
  int64_t interval_ms;
  int64_t created_at;
} TimerCtx;

static int ticker(int64_t ts, sched_task_t *task) {
  TimerCtx *ctx = task->udata;

  printf("[%lld ms] tick!\n", (long long)(ts - ctx->created_at));

  if (ts - ctx->created_at >= 5000) {
    printf("5 seconds elapsed, stopping.\n");
    free(ctx);
    return SCHED_DONE;
  }

  return sched_sleep(ctx->interval_ms);
}

int main(void) {
  TimerCtx *ctx = calloc(1, sizeof(TimerCtx));

  ctx->created_at  = sched_now_ms();
  ctx->interval_ms = 1000;

  sched_create(NULL, ticker, ctx);
  sched_main();
  return 0;
}
