#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#include "src/scheduler.h"

typedef struct {
  int64_t interval_ms;
  int64_t created_at;
} TimerCtx;

static int ticker(int64_t ts, pt_task_t *task) {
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

  struct timeval now;
  gettimeofday(&now, NULL);
  ctx->created_at  = (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;
  ctx->interval_ms = 1000;

  sched_create(ticker, ctx);
  sched_main();
  sched_shutdown();
  return 0;
}
