#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "src/scheduler.h"

typedef struct {
  int pipe_fd;
  int fds[2];
  int watching;
} ReaderCtx;

static int writer_task(int64_t ts, pt_task_t *task) {
  static int count = 0;
  int       *fd    = task->udata;
  (void)ts;

  char msg[32];
  int  len = snprintf(msg, sizeof(msg), "message #%d\n", ++count);
  write(*fd, msg, len);

  if (count >= 3) {
    write(*fd, "quit\n", 5);
    close(*fd);
    free(fd);
    return SCHED_DONE;
  }

  return sched_sleep(200);
}

static int reader_task(int64_t ts, pt_task_t *task) {
  ReaderCtx *ctx = task->udata;
  (void)ts;

  if (!ctx->watching) {
    sched_watch(ctx->fds);
    ctx->watching = 1;
    return SCHED_YIELD;
  }

  char    buf[256];
  ssize_t n = read(ctx->pipe_fd, buf, sizeof(buf) - 1);
  if (n > 0) {
    buf[n] = '\0';
    printf("[reader] %s", buf);
  }
  if (n <= 0 || (n > 0 && strncmp(buf, "quit\n", 5) == 0)) {
    close(ctx->pipe_fd);
    free(ctx);
    return SCHED_DONE;
  }

  return SCHED_YIELD;
}

int main(void) {
  int pipefd[2];
  if (pipe(pipefd) < 0) {
    perror("pipe");
    return 1;
  }

  int *wfd = calloc(1, sizeof(int));
  *wfd     = pipefd[1];

  ReaderCtx *rctx = calloc(1, sizeof(ReaderCtx));
  rctx->pipe_fd   = pipefd[0];
  rctx->fds[0]    = 1;
  rctx->fds[1]    = rctx->pipe_fd;

  sched_create(reader_task, rctx);
  sched_create(writer_task, wfd);
  sched_main();
  sched_shutdown();
  return 0;
}
