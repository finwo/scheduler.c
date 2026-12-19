#include "test.h"

int test_failures = 0;
int test_checks   = 0;

int main(void) {
  sched_init();

  printf("core\n");
  RUN(test_create_null);
  RUN(test_run_once);
  RUN(test_udata);
  RUN(test_round_robin);
  RUN(test_cede);
  RUN(test_stack_locals);
  RUN(test_stack_sse);
  RUN(test_stack_deep_ok);
#if !SCHED_HAVE_WFE
  RUN(test_stack_overflow);
#endif
  RUN(test_remove_null);
  RUN(test_remove_before_run);
  RUN(test_remove_self);
  RUN(test_remove_other);
  RUN(test_spawn_child);
  RUN(test_join_waits);
  RUN(test_join_two);
  RUN(test_join_self);
  RUN(test_join_removed);
  RUN(test_join_outside);
  RUN(test_join_reuse);

#if SCHED_DYNAMIC_TASK
  printf("\narenas\n");
  RUN(test_arena_grow);
  RUN(test_arena_reuse);
  RUN(test_arena_release);
#endif

  printf("\ntimers\n");
  RUN(test_delay_elapsed);
  RUN(test_delay_zero);
  RUN(test_delay_negative);
  RUN(test_delay_order);
  RUN(test_delay_removed);

#if SCHED_HAVE_FDS
  printf("\nio\n");
  RUN(test_fd_outside);
  RUN(test_fd_readable);
  RUN(test_fd_multi);
  RUN(test_fd_nval);
  RUN(test_fdset_outside);
  RUN(test_fdset_first);
  RUN(test_fdset_both);
  RUN(test_fdset_timeout);
  RUN(test_fdset_zero);
  RUN(test_fdset_dup);
  RUN(test_fdset_hup);
  RUN(test_fdset_nval);
  RUN(test_fdset_killed);
  RUN(test_fdset_sem_wake);
  RUN(test_fdset_grow);
#endif

  printf("\nsemaphores\n");
  RUN(test_sem_value);
  RUN(test_sem_wait);
  RUN(test_sem_multi);

  printf("\nthreads\n");
  RUN(test_threads_complete);
  RUN(test_threads_sem);
  RUN(test_threads_fd);
  RUN(test_threads_fdset);

  printf("\n%d checks, %d failures\n", test_checks, test_failures);
  return test_failures ? 1 : 0;
}
