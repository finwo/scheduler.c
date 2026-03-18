#include "src/scheduler.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

typedef struct {
    int64_t start;
    int ticks;
    int removed;
} ChildCtx;

typedef struct {
    int64_t start;
    int64_t max_age_ms;
    ChildCtx *child_ctx;
    int ticks;
} ParentCtx;

static int child_task(int64_t ts, pt_task_t *task) {
    ChildCtx *ctx = task->udata;
    if (ctx->removed) {
        free(ctx);
        return SCHED_DONE;
    }
    ctx->ticks++;
    printf("  [child] tick %d  (age: %lld ms)\n", ctx->ticks, (long long)(ts - ctx->start));
    return SCHED_RUNNING;
}

static int parent_task(int64_t ts, pt_task_t *task) {
    ParentCtx *ctx = task->udata;
    ctx->ticks++;
    int64_t age = ts - ctx->start;
    printf("[parent] tick %d (elapsed: %lld ms)\n", ctx->ticks, (long long)age);

    if (age >= ctx->max_age_ms) {
        printf("[parent] child is old enough, signaling it to stop.\n");
        ctx->child_ctx->removed = 1;
        free(ctx);
        return SCHED_DONE;
    }

    return SCHED_RUNNING;
}

int main(void) {
    struct timeval now;
    gettimeofday(&now, NULL);
    int64_t ts = (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;

    ChildCtx *child_ctx = calloc(1, sizeof(ChildCtx));
    child_ctx->start = ts;

    ParentCtx *parent_ctx = calloc(1, sizeof(ParentCtx));
    parent_ctx->start = ts;
    parent_ctx->max_age_ms = 2500;
    parent_ctx->child_ctx = child_ctx;

    sched_create(child_task, child_ctx);
    sched_create(parent_task, parent_ctx);
    sched_main();

    printf("Both tasks are gone. Goodbye.\n");
    return 0;
}
