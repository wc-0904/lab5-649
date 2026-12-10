#include <zephyr/drivers/adc.h>
#include "feedback.h"

static const struct adc_dt_spec inputs[] = {
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0),
#if LAB_NODE_ID == 3
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 1),
#endif
};

int feedback_adc_init(void)
{
	for (unsigned int i = 0; i < ARRAY_SIZE(inputs); i++) {
		if (!adc_is_ready_dt(&inputs[i])) {
			return -ENODEV;
		}
		int rc = adc_channel_setup_dt(&inputs[i]);
		if (rc) {
			return rc;
		}
	}
	return 0;
}

/* 5 A ACS712, equal divider: 1250 mV at rest and 92.5 mV/A. */
int8_t feedback_current_da(unsigned int channel)
{
	const struct adc_dt_spec *input = &inputs[channel];
	uint16_t raw;
	struct adc_sequence seq = {.buffer = &raw, .buffer_size = sizeof(raw)};
	if (adc_sequence_init_dt(input, &seq) || adc_read_dt(input, &seq)) {
		return CURRENT_UNKNOWN;
	}
	int mv = DIV_ROUND_CLOSEST((int)raw * 3300, 4095);
	if (mv < 600 || mv > 1900) {
		return CURRENT_UNKNOWN;
	}
	return DIV_ROUND_CLOSEST((mv - 1250) * 100, 925);
}
