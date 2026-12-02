#include <stdio.h>
#include <stdlib.h>

#include "src/scheduler.h"

typedef struct {
  int64_t    started;
  int64_t    max_age_ms;
  int64_t    child_started;
  sched_task_t *child;
  int        ticks;
} ParentCtx;

static int child_task(int64_t ts, sched_task_t *task) {
  int64_t started = *(int64_t *)task->udata;
  printf("  [child] alive (age: %lld ms)\n", (long long)(ts - started));
  return sched_sleep(500);
}

static int parent_task(int64_t ts, sched_task_t *task) {
  ParentCtx *ctx = task->udata;

  if (!ctx->child) {
    printf("[parent] spawning child.\n");
    ctx->child_started = sched_now_ms();
    ctx->child         = sched_create(NULL, child_task, &ctx->child_started);
  }

  ctx->ticks++;
  printf("[parent] tick %d (elapsed: %lld ms)\n", ctx->ticks, (long long)(ts - ctx->started));

  if (ts - ctx->started >= ctx->max_age_ms) {
    printf("[parent] child is old enough, removing it.\n");
    sched_remove(ctx->child);
    ctx->child = NULL;
    free(ctx);
    return SCHED_DONE;
  }

  return sched_sleep(500);
}

int main(void) {
  ParentCtx *parent  = calloc(1, sizeof(ParentCtx));
  parent->started    = sched_now_ms();
  parent->max_age_ms = 2500;

  sched_create(NULL, parent_task, parent);
  sched_main();

  printf("Both tasks are gone. Goodbye.\n");
  return 0;
}
