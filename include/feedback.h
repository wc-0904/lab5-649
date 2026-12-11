#ifndef DEMO_FEEDBACK_H
#define DEMO_FEEDBACK_H
#include <stdint.h>
#define CURRENT_UNKNOWN INT8_MIN
int feedback_adc_init(void);
int8_t feedback_current_da(unsigned int channel);
int wheels_init(void);
int wheels_update(unsigned int throttle, uint32_t period_ns);
int wheels_stop(uint32_t period_ns);
int8_t wheel_current_code(unsigned int side);
int8_t wheel_speed_code(unsigned int side);
#endif
