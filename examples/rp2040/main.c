// scheduler.c rp2040 example.
//
// Both cores run sched_main(). A task runs until it awaits; idle cores
// sleep in __wfe until the single hardware alarm or an IRQ signals work.
//
// Tasks:
//   at      USB CDC line shell (AT, AT+RST, AT+BOOTSEL, AT+RX)
//   tick    prints every second
//   listen  awaits a semaphore signalled from the HCS300 PWM IRQ
//   poke    drives S0 high for 10 ms every 3 s, simulating a key press
//
// HCS300 wiring: PWM=13, S0=14, S1=15, S2=26, S3=27. Press = HIGH.
//
// Stacks are sized for printf; the 256 B default is too small here.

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
static volatile uint32_t  burst_edges;
static volatile int       burst_open;
static volatile int64_t   burst_first_us;
static volatile int64_t   burst_last_us;

static void pwm_irq(uint gpio, uint32_t events) {
  (void)gpio;
  (void)events;
  int64_t now = time_us_64();
  if (!burst_open) {
    burst_open     = 1;
    burst_edges    = 0;
    burst_first_us = now;
    sched_sem_signal(&rx_sem, 1);
  }
  burst_edges++;
  burst_last_us = now;
  edge_count++;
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

static void at_task(void *udata) {
  (void)udata;
  char line[64];
  int  len = 0;

  for (;;) {
    int c = getchar_timeout_us(0);
    if (c == PICO_ERROR_TIMEOUT) {
      sched_delay(10);
      continue;
    }
    if (c == '\r' || c == '\n') {
      if (len == 0) continue;
      line[len] = '\0';
      len       = 0;
      handle_line(line);
      continue;
    }
    if (c >= ' ' && len < 63) line[len++] = (char)c;
  }
}

static void ticker_task(void *udata) {
  (void)udata;
  for (;;) {
    printf("tick %llu ms\r\n", (unsigned long long)sched_now_ms());
    sched_delay(1000);
  }
}

static void listener_task(void *udata) {
  (void)udata;
  for (;;) {
    sched_sem_await(&rx_sem);
    sched_delay(300);
    burst_open = 0;
    printf("+RX burst edges %lu over %llu us\r\n",
           (unsigned long)burst_edges,
           (unsigned long long)(burst_last_us - burst_first_us));
  }
}

// The HCS300 completes its ~98 ms packet after release and only repeats
// while the button stays held, so 10 ms gives exactly one transmission.
#define POKE_HOLD_MS 10

static void poke_task(void *udata) {
  (void)udata;
  for (;;) {
    sched_delay(3000);
    int64_t t0 = time_us_64();
    gpio_put(PIN_S0, 1);
    sched_delay(POKE_HOLD_MS);
    gpio_put(PIN_S0, 0);
    printf("+POKE S0 held %llu us\r\n",
           (unsigned long long)(time_us_64() - t0));
  }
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

  struct sched_opts opts;
  opts.stack_size = 2048;
  opts.udata      = NULL;

  sched_create(at_task, &opts);
  sched_create(ticker_task, &opts);
  sched_create(listener_task, &opts);
  sched_create(poke_task, &opts);

  multicore_launch_core1(core1_entry);
  sched_main();
  return 0;
}
