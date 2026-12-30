/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <ulmk/microkernel.h>

#define ulmk_cpu_id() 2u
#include <components/smp_tps_pwm/src/root_thread.c>

static ulmk_dev_t adc = { .ep = 2u, .class = ULMK_DEV_CLASS_ADC, .flags = ULMK_DEV_F_PURE };
static ulmk_dev_t pwm[2] = {
	{ .ep = 3u, .class = ULMK_DEV_CLASS_PWM, .flags = ULMK_DEV_F_PURE },
	{ .ep = 3u, .class = ULMK_DEV_CLASS_PWM, .flags = ULMK_DEV_F_PURE },
};
static int adc_rc;
static uint16_t sample;
static uint32_t applied[2];
static uint32_t writes;
static int pwm_rc;

int ulmk_adc_read(ulmk_dev_t *dev, uint8_t ch, uint16_t *out)
{
	assert(dev == &adc && ch == 0u);
	if (adc_rc == ULMK_OK) {
		*out = sample;
	}
	return adc_rc;
}

int ulmk_pwm_set_duty(ulmk_dev_t *dev, uint8_t ch, uint32_t duty)
{
	assert(ch < 2u && dev == &pwm[ch]);
	writes++;
	if (pwm_rc == ULMK_OK) {
		applied[ch] = duty;
	}
	return pwm_rc;
}

static void update(uint16_t raw, int expected)
{
	ulmk_msg_t msg;
	uint32_t duty;

	sample = raw;
	assert(sample_tps(&adc, MSG_READ_TPS, &msg) == expected);
	assert(msg.words[2] == 2u && (int32_t)msg.words[3] == expected);
	assert(apply_tps(&pwm[0], 0, &msg, &duty) == expected);
	assert(apply_tps(&pwm[1], 1, &msg, &duty) == expected);
}

int main(void)
{
	ulmk_msg_t msg;
	uint32_t duty;

	update(4095, ULMK_OK);
	assert(applied[0] == 1000 && applied[1] == 0);
	update(2047, ULMK_OK);
	assert(applied[0] == 499 && applied[1] == 501);
	adc_rc = ULMK_ETIMEOUT;
	update(0, ULMK_ETIMEOUT);
	assert(writes == 4 && applied[0] == 499 && applied[1] == 501);
	adc_rc = ULMK_OK;
	update(4096, ULMK_EINVAL);
	assert(writes == 4);
	update(0, ULMK_OK);
	assert(writes == 6 && applied[0] == 0 && applied[1] == 1000);
	assert(sample_tps(&adc, 42, &msg) == ULMK_EINVAL);
	assert(sample_tps(&adc, MSG_READ_TPS, &msg) == ULMK_OK);
	pwm_rc = ULMK_EPERM;
	assert(apply_tps(&pwm[1], 1, &msg, &duty) == ULMK_EPERM);
	puts("SMP TPS/PWM: PASS");
	return 0;
}
