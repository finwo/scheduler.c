#include "src/scheduler.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#define BUF_SIZE 64

typedef struct {
    int reader_fd;
    int writer_fd;
    int fds_reader[2];
    char buf[BUF_SIZE];
    int done;
    int64_t last_write;
} SharedCtx;

static int reader_task(int64_t ts, pt_task_t *task) {
    (void)ts;
    SharedCtx *ctx = task->udata;

    int ready = sched_has_data(ctx->fds_reader);
    if (ready >= 0) {
        ssize_t n = read(ready, ctx->buf, BUF_SIZE - 1);
        if (n > 0) {
            ctx->buf[n] = '\0';
            printf("[reader] received: \"%s\"\n", ctx->buf);
        }
        if (n == 0 || (n > 0 && strncmp(ctx->buf, "done\n", 5) == 0)) {
            ctx->done = 1;
        }
    }

    if (ctx->done) {
        close(ctx->reader_fd);
        ctx->reader_fd = -1;
        return SCHED_DONE;
    }

    return SCHED_RUNNING;
}

static int writer_task(int64_t ts, pt_task_t *task) {
    SharedCtx *ctx = task->udata;

    if (ctx->done) {
        return SCHED_DONE;
    }

    if (ts - ctx->last_write >= 200) {
        static int count = 0;
        char msg[32];
        int len = snprintf(msg, sizeof(msg), "message #%d\n", ++count);
        write(ctx->writer_fd, msg, len);
        ctx->last_write = ts;

        if (count >= 3) {
            snprintf(msg, sizeof(msg), "done\n");
            write(ctx->writer_fd, msg, 4);
            close(ctx->writer_fd);
            ctx->writer_fd = -1;
        }
    }

    return SCHED_RUNNING;
}

static int shutdown_task(int64_t ts, pt_task_t *task) {
    (void)ts;
    SharedCtx *ctx = task->udata;

    if (ctx->done && ctx->reader_fd < 0 && ctx->writer_fd < 0) {
        printf("[shutdown] all done, cleaning up.\n");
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

    SharedCtx *ctx = calloc(1, sizeof(SharedCtx));
    ctx->reader_fd = pipefd[0];
    ctx->writer_fd = pipefd[1];
    ctx->fds_reader[0] = 1;
    ctx->fds_reader[1] = ctx->reader_fd;

    struct timeval now;
    gettimeofday(&now, NULL);
    ctx->last_write = (int64_t)now.tv_sec * 1000 + now.tv_usec / 1000;

    sched_create(writer_task, ctx);
    sched_create(reader_task, ctx);
    sched_create(shutdown_task, ctx);
    sched_main();
    return 0;
}
