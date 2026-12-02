// scheduler.c rp2040 example.
//
// Both cores run sched_main(). Idle cores park in __wfe, woken by the one
// hardware alarm at the nearest deadline or by __sev() from an IRQ.
//
// Tasks:
//   at      USB CDC line shell (AT, AT+RST, AT+BOOTSEL, AT+RX)
//   tick    prints every second, exercises the alarm path
//   listen  parked on a semaphore, signalled from the HCS300 PWM IRQ
//   poke    drives S0 high every 3 s, simulating a button press
//
// HCS300 wiring: PWM=13, S0=14, S1=15, S2=26, S3=27. Press = HIGH.

#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/bootrom.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"

#include <stdio.h>
#include <string.h>

#include "scheduler.h"
#include "sched-sem.h"

#define PIN_PWM 13
#define PIN_S0  14
#define PIN_S1  15
#define PIN_S2  26
#define PIN_S3  27

static struct sched_sem rx_sem;
static volatile uint32_t  edge_count;
static volatile int       burst_open;

static void pwm_irq(uint gpio, uint32_t events) {
  (void)gpio;
  (void)events;
  edge_count++;
  if (!burst_open) {
    burst_open = 1;
    sched_sem_signal(&rx_sem, 1);
  }
}

static void handle_line(char *line) {
  if (strcmp(line, "AT") == 0) {
    printf("\r\nOK\r\n");
  } else if (strcmp(line, "AT+BOOTSEL") == 0) {
    printf("\r\nOK\r\n");
    reset_usb_boot(0, 0);
  } else if (strcmp(line, "AT+RST") == 0) {
    printf("\r\nOK\r\n");
    watchdog_reboot(0, 0, 100);
  } else if (strcmp(line, "AT+RX") == 0) {
    printf("\r\n+RX edges %lu\r\nOK\r\n", (unsigned long)edge_count);
  } else {
    printf("\r\nERROR\r\n");
  }
}

static int at_loop(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  static char line[64];
  static int  len;

  int c = getchar_timeout_us(0);
  if (c == PICO_ERROR_TIMEOUT) return sched_sleep(10);

  if (c == '\r' || c == '\n') {
    if (len == 0) return SCHED_YIELD;
    line[len] = '\0';
    len       = 0;
    handle_line(line);
    return SCHED_YIELD;
  }
  if (c >= ' ' && len < 63) line[len++] = (char)c;
  return SCHED_YIELD;
}

static int ticker_loop(int64_t ts, sched_task_t *task) {
  (void)task;
  printf("tick %llu ms\r\n", (unsigned long long)ts);
  return sched_sleep(1000);
}

static int listener_loop(int64_t ts, sched_task_t *task) {
  (void)ts;
  intptr_t phase = (intptr_t)task->udata;
  if (phase == 0) {
    sched_sem_wait(&rx_sem);
    printf("+RX burst start, edges %lu\r\n", (unsigned long)edge_count);
    task->udata = (void *)1;
    return sched_sleep(300);
  }
  task->udata = NULL;
  burst_open  = 0;
  printf("+RX burst end, edges %lu\r\n", (unsigned long)edge_count);
  return SCHED_YIELD;
}

static int poke_loop(int64_t ts, sched_task_t *task) {
  (void)ts;
  (void)task;
  static int phase;
  if (phase == 0) {
    gpio_put(PIN_S0, 1);
    printf("+POKE S0 high\r\n");
    phase = 1;
    return sched_sleep(10);
  }
  gpio_put(PIN_S0, 0);
  phase = 0;
  return sched_sleep(3000);
}

static void core1_entry(void) {
  sched_main();
}

int main(void) {
  stdio_init_all();
  sleep_ms(1500);
  printf("\r\nsched-rp2040  PWM=13 S0=14 S1=15 S2=26 S3=27\r\n");

  sched_init();
  sched_sem_init(&rx_sem, 0);

  gpio_init(PIN_S0);
  gpio_set_dir(PIN_S0, GPIO_OUT);
  gpio_put(PIN_S0, 0);
  gpio_init(PIN_S1);
  gpio_set_dir(PIN_S1, GPIO_OUT);
  gpio_put(PIN_S1, 0);
  gpio_init(PIN_S2);
  gpio_set_dir(PIN_S2, GPIO_OUT);
  gpio_put(PIN_S2, 0);
  gpio_init(PIN_S3);
  gpio_set_dir(PIN_S3, GPIO_OUT);
  gpio_put(PIN_S3, 0);

  gpio_init(PIN_PWM);
  gpio_set_dir(PIN_PWM, GPIO_IN);
  gpio_pull_down(PIN_PWM);
  gpio_set_irq_enabled_with_callback(PIN_PWM, GPIO_IRQ_EDGE_RISE, true,
                                     &pwm_irq);

  sched_create(NULL, at_loop, NULL);
  sched_create(NULL, ticker_loop, NULL);
  sched_create(NULL, listener_loop, NULL);
  sched_create(NULL, poke_loop, NULL);

  multicore_launch_core1(core1_entry);
  sched_main();
  return 0;
}
