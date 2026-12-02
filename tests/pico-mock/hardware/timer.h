#ifndef MOCK_HARDWARE_TIMER_H
#define MOCK_HARDWARE_TIMER_H

// Host mock of the rp2040 timer API. Alarms fire from a background thread.

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint64_t t;
} absolute_time_t;

static inline absolute_time_t from_us_since_boot(uint64_t us) {
  absolute_time_t t = {us};
  return t;
}

static inline uint64_t to_us_since_boot(absolute_time_t t) { return t.t; }

uint64_t time_us_64(void);

typedef void (*hardware_alarm_callback_t)(unsigned int alarm_num);

int  hardware_alarm_claim_unused(bool required);
void hardware_alarm_set_callback(unsigned int alarm_num,
                                 hardware_alarm_callback_t callback);
bool hardware_alarm_set_target(unsigned int alarm_num, absolute_time_t target);
void hardware_alarm_cancel(unsigned int alarm_num);

#endif
