CFLAGS+=-DFINWO_HAVE_SCHEDULER=1
SRC+={{module.dirname}}/src/scheduler.c
SRC+={{module.dirname}}/src/scheduler-context.S
SRC+={{module.dirname}}/src/sched-sem.c
