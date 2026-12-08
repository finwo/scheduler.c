#include <poll.h>
#include <stdio.h>
#include <unistd.h>

#include "scheduler.h"

static int a[2];
static int b[2];

static void consumer(void *udata) {
  (void)udata;
  char buf[64];

  for (int i = 0; i < 6; i++) {
    struct pollfd pfds[2];
    pfds[0].fd      = a[0];
    pfds[0].events  = POLLIN;
    pfds[0].revents = 0;
    pfds[1].fd      = b[0];
    pfds[1].events  = POLLIN;
    pfds[1].revents = 0;

    int n = sched_fd_set_await(pfds, 2, 200);
    if (n < 0) return;
    if (!n) {
      printf("tick\n");
      continue;
    }
    for (int k = 0; k < 2; k++) {
      if (!pfds[k].revents) continue;
      ssize_t r = read(pfds[k].fd, buf, sizeof(buf) - 1);
      if (r > 0) {
        buf[r] = '\0';
        printf("%c: %s", 'a' + k, buf);
      }
    }
  }
}

static void producer(void *udata) {
  (void)udata;
  for (int i = 0; i < 3; i++) {
    sched_delay(150);
    if (write(a[1], "hello a\n", 8) < 0) return;
    sched_delay(150);
    if (write(b[1], "hello b\n", 8) < 0) return;
  }
}

int main(void) {
  if (pipe(a) != 0) return 1;
  if (pipe(b) != 0) return 1;
  sched_init();
  sched_spawn(consumer, NULL);
  sched_spawn(producer, NULL);
  int rc = sched_main();
  close(a[0]);
  close(a[1]);
  close(b[0]);
  close(b[1]);
  return rc;
}
