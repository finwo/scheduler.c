#include "test.h"

int test_failures = 0;
int test_checks   = 0;

int main(void) {
  sched_init();

  printf("core\n");
  RUN(test_create_null);
  RUN(test_run_once);
  RUN(test_yield);
  RUN(test_error);
  RUN(test_udata);
  RUN(test_timestamp);
  RUN(test_round_robin);
  RUN(test_remove_null);
  RUN(test_remove_before_run);
  RUN(test_remove_self);
  RUN(test_remove_other);
  RUN(test_remove_twice);
  RUN(test_reuse);
  RUN(test_spawn_child);

  printf("\ntimers\n");
  RUN(test_sleep_zero);
  RUN(test_sleep_elapsed);
  RUN(test_sleep_negative);
  RUN(test_sleep_order);
  RUN(test_sleep_removed);

#if SCHED_HAVE_FDS
  printf("\nio\n");
  RUN(test_watch_outside);
  RUN(test_watch_pipe);
  RUN(test_watch_multi);
  RUN(test_watch_negative);
  RUN(test_watch_clear);
  RUN(test_watch_shrink);
  RUN(test_watch_pollnval);
#endif

  printf("\nsemaphores\n");
  RUN(test_sem_value);
  RUN(test_sem_wait);
  RUN(test_sem_multi);

  printf("\nthreads\n");
  RUN(test_threads_complete);
  RUN(test_threads_sem);
  RUN(test_threads_fd);

  printf("\n%d checks, %d failures\n", test_checks, test_failures);
  return test_failures ? 1 : 0;
}
