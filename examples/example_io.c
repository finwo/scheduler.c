#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "scheduler.h"

static int fds[2];

static void reader(void *udata) {
  (void)udata;
  char buf[64];
  for (int i = 0; i < 3; i++) {
    sched_fd_await(fds[0], POLLIN);
    ssize_t n = read(fds[0], buf, sizeof(buf) - 1);
    if (n > 0) {
      buf[n] = '\0';
      printf("read: %s", buf);
    }
  }
}

static void writer(void *udata) {
  (void)udata;
  for (int i = 0; i < 3; i++) {
    sched_delay(100);
    if (write(fds[1], "line\n", 5) < 0) return;
  }
}

int main(void) {
  if (pipe(fds) != 0) return 1;
  sched_init();
  sched_spawn(reader, NULL);
  sched_spawn(writer, NULL);
  int rc = sched_main();
  close(fds[0]);
  close(fds[1]);
  return rc;
}
