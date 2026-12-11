#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>
#include "encoder.h"
#include "feedback.h"
#include "lab_io.h"

/* Nominal thresholds for the divided 5 A ACS712 inputs, in 0.1 A units. */
#define OVERLOAD_DA 20
#define OPEN_LOAD_DA 1
struct wheel {
	int rpm_milli, duty, reverse_ms, stall_ms, overload_ms, open_ms, invalid_ms;
	atomic_t speed, current;
};
static struct wheel wheels[2];
static struct encoder_snapshot previous;
static int target_rpm, integral;
static const int direction[2] = {-1, 1};

int wheels_init(void)
{
	int rc = encoders_init();
	if (!rc) {
		encoders_snapshot(&previous);
		for (int i = 0; i < 2; i++) {
			atomic_set(&wheels[i].current, CURRENT_UNKNOWN);
		}
	}
	return rc;
}

int wheels_stop(uint32_t period_ns)
{
	target_rpm = integral = 0;
	for (int i = 0; i < 2; i++) {
		struct wheel *w = &wheels[i];
		w->reverse_ms = w->stall_ms = 0;
		w->open_ms = w->invalid_ms = w->duty = 0;
	}
	return lab_io_motors(period_ns, 0, 0);
}

int8_t wheel_speed_code(unsigned int side)
{
	return atomic_get(&wheels[side].speed);
}

int8_t wheel_current_code(unsigned int side)
{
	return atomic_get(&wheels[side].current);
}

static const char *wheel_fault(struct wheel *w, bool commanded, bool moved, int rpm, int current, int dt)
{
	bool driven = w->duty > 0;
	bool loaded = w->duty >= 500 && target_rpm >= 5;
	w->reverse_ms = driven && rpm < -5 ? w->reverse_ms + dt : 0;
	w->stall_ms = commanded && !moved ? w->stall_ms + dt : 0;
	w->invalid_ms = driven && current == CURRENT_UNKNOWN ? w->invalid_ms + dt : 0;
	w->overload_ms = current != CURRENT_UNKNOWN && abs(current) >= OVERLOAD_DA ?
		MIN(100, w->overload_ms + dt) : 0;
	w->open_ms = loaded && abs(rpm) < 2 && abs(current) <= OPEN_LOAD_DA ? w->open_ms + dt : 0;
	if (w->overload_ms >= 100) return "overcurrent";
	if (w->invalid_ms >= 100) return "current signal invalid";
	if (w->open_ms >= 300) return "open load suspected";
	if (w->reverse_ms >= 200) return "reverse motion";
	if (w->stall_ms >= 1500) return "sustained stall";
	return NULL;
}

int wheels_update(unsigned int throttle, uint32_t period_ns)
{
	struct encoder_snapshot sample;
	encoders_snapshot(&sample);
	int64_t dt = sample.timestamp_ms - previous.timestamp_ms;
	if (dt <= 0) return 0;
	bool bad = sample.read_errors != previous.read_errors || (throttle && dt >= 60);
	bool current_fault = false;
	int rpm[2];
	int step = MIN(dt, 60);
	int desired = throttle * 120 / 100;
	target_rpm = MIN(desired, target_rpm + MAX(1, 120 * step / 1000));
	for (int i = 0; i < 2; i++) {
		struct wheel *w = &wheels[i];
		int64_t edges = direction[i] * (sample.counts[i] - previous.counts[i]);
		int64_t measured = edges * 60000000 / (ENCODER_COUNTS_PER_REV * dt);
		bad |= sample.invalid_transitions[i] - previous.invalid_transitions[i] > 8;
		w->rpm_milli += (measured - w->rpm_milli) * dt / (80 + dt);
		rpm[i] = DIV_ROUND_CLOSEST(w->rpm_milli, 1000);
		atomic_set(&w->speed, CLAMP(DIV_ROUND_CLOSEST(rpm[i], 2), -127, 127));
		int current = feedback_current_da(i);
		atomic_set(&w->current, current);
		bool moved = sample.transitions[i] != previous.transitions[i];
		const char *fault = wheel_fault(w, throttle != 0, moved, rpm[i], current, step);
		if (fault) {
			current_fault |= w->overload_ms >= 100 || w->invalid_ms >= 100 || w->open_ms >= 300;
			if (throttle) {
				printk("drive fault: %s %s rpm=%d current_dA=%d\n",
				       i ? "right" : "left", fault, rpm[i], current);
			}
			bad = true;
		}
	}
	previous = sample;
	if (!throttle || bad) {
		int rc = wheels_stop(period_ns);
		if (current_fault) return -ERANGE;
		return bad ? -EIO : rc;
	}

	int average = (rpm[0] + rpm[1]) / 2;
	int error = target_rpm - average;
	int base = 500 + 300 * target_rpm / 120 + 4 * error;
	int proposed = CLAMP(integral + error * step, -500000, 500000);
	int demand = base + proposed / 1250;
	if ((demand <= 1000 || error < 0) && (demand >= 0 || error > 0)) {
		integral = proposed;
	}
	uint32_t pulse[2];
	for (int i = 0; i < 2; i++) {
		struct wheel *w = &wheels[i];
		int duty = base + integral / 1250 + 4 * (average - rpm[i]);
		if (w->stall_ms >= 200) {
			duty = MAX(duty, w->duty + MAX(1, step / 2));
		}
		w->duty = CLAMP(duty, 0, 1000);
		pulse[i] = period_ns * w->duty / 1000;
	}
	return lab_io_motors(period_ns, pulse[1], pulse[0]);
}
