#include "src/scheduler.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    int pipe_fd;
    int fds[2];
    int64_t last_write;
} WriterCtx;

typedef struct {
    int pipe_fd;
    int fds[2];
    int done;
} ReaderCtx;

static int writer_task(int64_t ts, pt_task_t *task) {
    static int count = 0;
    WriterCtx *ctx = task->udata;

    if (ts - ctx->last_write >= 200) {
        char msg[32];
        int len = snprintf(msg, sizeof(msg), "message #%d\n", ++count);
        write(ctx->pipe_fd, msg, len);
        ctx->last_write = ts;

        if (count >= 3) {
            snprintf(msg, sizeof(msg), "quit\n");
            write(ctx->pipe_fd, msg, 4);
            close(ctx->pipe_fd);
            free(ctx);
            return SCHED_DONE;
        }
    }

    return SCHED_RUNNING;
}

static int reader_task(int64_t ts, pt_task_t *task) {
    (void)ts;
    ReaderCtx *ctx = task->udata;

    int ready = sched_has_data(ctx->fds);
    if (ready >= 0) {
        char buf[256];
        ssize_t n = read(ready, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            printf("[reader] %s", buf);
        }
        if (n == 0 || (n > 0 && strncmp(buf, "quit\n", 5) == 0)) {
            ctx->done = 1;
        }
    }

    if (ctx->done) {
        close(ctx->pipe_fd);
        free(ctx);
        return SCHED_DONE;
    }

    return SCHED_RUNNING;
}

int main(void) {
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        return 1;
    }

    WriterCtx *wctx = calloc(1, sizeof(WriterCtx));
    wctx->pipe_fd = pipefd[1];

    ReaderCtx *rctx = calloc(1, sizeof(ReaderCtx));
    rctx->pipe_fd = pipefd[0];
    rctx->fds[0] = 1;
    rctx->fds[1] = rctx->pipe_fd;

    struct timeval now;
    gettimeofday(&now, NULL);
    wctx->last_write = (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;

    sched_create(writer_task, wctx);
    sched_create(reader_task, rctx);
    sched_main();
    return 0;
}
