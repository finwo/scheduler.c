#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "src/scheduler.h"

#define BUF_SIZE 64

typedef struct {
  int  reader_fd;
  int  writer_fd;
  int  fds_reader[2];
  int  watching;
  int  count;
  char buf[BUF_SIZE];
} SharedCtx;

static int reader_task(int64_t ts, pt_task_t *task) {
  SharedCtx *ctx = task->udata;
  (void)ts;

  if (!ctx->watching) {
    sched_watch(ctx->fds_reader);
    ctx->watching = 1;
    return SCHED_YIELD;
  }

  ssize_t n = read(ctx->reader_fd, ctx->buf, BUF_SIZE - 1);
  if (n > 0) {
    ctx->buf[n] = '\0';
    printf("[reader] received: \"%s\"\n", ctx->buf);
  }
  if (n <= 0 || (n > 0 && strncmp(ctx->buf, "done\n", 5) == 0)) {
    close(ctx->reader_fd);
    ctx->reader_fd = -1;
    return SCHED_DONE;
  }

  return SCHED_YIELD;
}

static int writer_task(int64_t ts, pt_task_t *task) {
  SharedCtx *ctx = task->udata;
  (void)ts;

  char msg[32];
  int  len = snprintf(msg, sizeof(msg), "message #%d\n", ++ctx->count);
  write(ctx->writer_fd, msg, len);

  if (ctx->count >= 3) {
    write(ctx->writer_fd, "done\n", 5);
    close(ctx->writer_fd);
    ctx->writer_fd = -1;
    return SCHED_DONE;
  }

  return sched_sleep(200);
}

int main(void) {
  int pipefd[2];
  if (pipe(pipefd) < 0) {
    perror("pipe");
    return 1;
  }

  SharedCtx *ctx     = calloc(1, sizeof(SharedCtx));
  ctx->reader_fd     = pipefd[0];
  ctx->writer_fd     = pipefd[1];
  ctx->fds_reader[0] = 1;
  ctx->fds_reader[1] = ctx->reader_fd;

  sched_create(writer_task, ctx);
  sched_create(reader_task, ctx);
  sched_main();
  sched_shutdown();

  free(ctx);
  printf("[main] all done, cleaned up.\n");
  return 0;
}
