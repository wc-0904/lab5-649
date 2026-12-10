#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include "encoder.h"
#include "feedback.h"
#include "lab_io.h"

static struct encoder_snapshot previous;
static int32_t rpm_milli[2], integral[2], reverse_ms[2], stall_ms[2];
static atomic_t speed_code[2];
static const int direction[2] = {-1, 1};
static int target_rpm;

int wheels_init(void)
{
	int rc = encoders_init();
	if (!rc) {
		encoders_snapshot(&previous);
	}
	return rc;
}

int wheels_stop(uint32_t period_ns)
{
	target_rpm = 0;
	for (int i = 0; i < 2; i++) {
		integral[i] = reverse_ms[i] = stall_ms[i] = 0;
	}
	return lab_io_motors(period_ns, 0, 0);
}

int8_t wheel_speed_code(unsigned int side)
{
	return atomic_get(&speed_code[side]);
}

/* Signed RPM from the Lab 2 x4 decoder. Both wheels have their own PI state. */
int wheels_update(unsigned int throttle, uint32_t period_ns)
{
	struct encoder_snapshot sample;
	encoders_snapshot(&sample);
	int64_t dt = sample.timestamp_ms - previous.timestamp_ms;
	if (dt <= 0) {
		return 0;
	}
	bool bad = sample.read_errors != previous.read_errors || (throttle && dt >= 60);
	int desired = throttle * 120 / 100;
	target_rpm = MIN(desired, target_rpm + MAX(1, (int)(120 * MIN(dt, 60) / 1000)));
	uint32_t pulse[2] = {0};
	for (int i = 0; i < 2; i++) {
		int64_t edges = direction[i] * (sample.counts[i] - previous.counts[i]);
		int64_t measured = edges * 60000000 / (ENCODER_COUNTS_PER_REV * dt);
		bad |= sample.invalid_transitions[i] - previous.invalid_transitions[i] > 8;
		rpm_milli[i] += (measured - rpm_milli[i]) * dt / (80 + dt);
		int rpm = DIV_ROUND_CLOSEST(rpm_milli[i], 1000);
		atomic_set(&speed_code[i], CLAMP(DIV_ROUND_CLOSEST(rpm, 2), -127, 127));
		if (throttle == 0) {
			continue;
		}
		int error = target_rpm - rpm;
		int feedforward = 500 + 300 * target_rpm / 120;
		int candidate = CLAMP(integral[i] + error * (int)MIN(dt, 60), -500000, 500000);
		int duty = feedforward + 4 * error + candidate / 1250;
		if ((duty <= 1000 || error < 0) && (duty >= 0 || error > 0)) {
			integral[i] = candidate;
		}
		duty = CLAMP(feedforward + 4 * error + integral[i] / 1250, 0, 1000);
		pulse[i] = period_ns * duty / 1000;
		reverse_ms[i] = rpm < -5 ? reverse_ms[i] + dt : 0;
		stall_ms[i] = target_rpm >= 5 && rpm < 2 && duty >= 500 ? stall_ms[i] + dt : 0;
		bad |= reverse_ms[i] >= 200 || stall_ms[i] >= 1500;
	}
	previous = sample;
	if (bad || !throttle) {
		int rc = wheels_stop(period_ns);
		return bad ? -EIO : rc;
	}
	return lab_io_motors(period_ns, pulse[1], pulse[0]);
}
