/* SPDX-License-Identifier: MIT */
/*
 * smp_tps_pwm — 3-core SMP demo (TC275 Lite).
 *
 *   CPU2  TPS server: IPC service that samples the pot via ulmk_adc_read
 *   CPU0  client: duty LED1 PWM rises with TPS (throttle body bank A)
 *   CPU1  client: duty LED2 PWM falls with TPS (complementary bank B)
 *
 *
 * Build: --enable-smp --component smp_tps_pwm
 * UART:  often /dev/ttyUSB1 when USB0 is an ESP adapter.
 */

#include <stdint.h>
#include <ulmk/microkernel.h>
#include <ulmk/linker.h>
#include <ulmk/adc.h>
#include <ulmk/pwm.h>
#include "board_config.h"
#include "board_console.h"
#include "board_timer.h"

#define ADC_CH		0u
#define PWM_CH_LED1	0u
#define PWM_CH_LED2	1u
#define PWM_FREQ_HZ	1000u
#define ADC_FS		4095u
#define PERIOD_US	100000u	/* 10 Hz clients */
#define MSG_READ_TPS	1u

static ULMK_PRIVATE ulmk_ep_t g_tps_ep;

static int sample_tps(ulmk_dev_t *adc, uint32_t label, ulmk_msg_t *reply)
{
	uint16_t raw;
	int rc;

	*reply = (ulmk_msg_t){ .label = MSG_READ_TPS };
	reply->words[2] = ulmk_cpu_id();
	rc = label == MSG_READ_TPS ? ulmk_adc_read(adc, ADC_CH, &raw) : ULMK_EINVAL;
	if (rc == ULMK_OK && raw > ADC_FS) {
		rc = ULMK_EINVAL;
	}
	if (rc == ULMK_OK) {
		reply->words[0] = raw;
		reply->words[1] = ((uint32_t)raw * 1000u) / ADC_FS;
	}
	reply->words[3] = (uint32_t)rc;
	return rc;
}

static void thr_tps_server(void *arg)
{
	ulmk_ep_t ep = (ulmk_ep_t)(uintptr_t)arg;
	ulmk_dev_t adc;
	ulmk_msg_t msg;
	ulmk_msg_t reply;
	ulmk_tid_t sender;
	int open_rc;
	int rc;

	open_rc = ulmk_device_open("/dev/adc0", &adc);
	board_console_printf("smp_tps_pwm: TPS server on CPU%u\r\n",
			     ulmk_cpu_id());

	for (;;) {
		rc = ulmk_ep_recv(ep, &msg, &sender);
		if (rc != ULMK_OK) {
			continue;
		}
		/* Answer even on lookup failure: the two clients may already be waiting. */
		if (open_rc == ULMK_OK) {
			rc = sample_tps(&adc, msg.label, &reply);
		} else {
			rc = open_rc;
			reply = (ulmk_msg_t){ .label = MSG_READ_TPS, .words = {
				[3] = (uint32_t)rc,
			} };
		}
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			board_console_puts("smp_tps_pwm: TPS reply failed\r\n");
			continue;
		}
		if (rc != ULMK_OK) {
			board_console_printf("smp_tps_pwm: TPS sample rc=%d\r\n", rc);
			continue;
		}
		board_console_printf(
			"smp_tps_pwm: CPU2 servo raw=%u duty=%u\r\n",
			reply.words[0], reply.words[1]);
	}
}

/* Hold the last configured duty on failure, including the initial 0/1000
 * pair before the first valid sample. Zero itself is a valid reading.
 */
static int apply_tps(ulmk_dev_t *pwm, uint8_t led_ch, const ulmk_msg_t *msg,
		     uint32_t *duty)
{
	int rc = (int32_t)msg->words[3];

	if (rc != ULMK_OK) {
		return rc;
	}
	if (msg->label != MSG_READ_TPS || msg->words[1] > 1000u) {
		return ULMK_EINVAL;
	}
	*duty = led_ch == PWM_CH_LED1 ? msg->words[1] : 1000u - msg->words[1];
	return ulmk_pwm_set_duty(pwm, led_ch, *duty);
}

static void thr_client(void *arg)
{
	uint32_t led_ch = (uint32_t)(uintptr_t)arg;
	ulmk_dev_t pwm;
	uint32_t duty;
	int rc;
	uint32_t cpu = ulmk_cpu_id();

	rc = ulmk_device_open("/dev/pwm0", &pwm);
	if (rc != ULMK_OK) {
		board_console_printf("smp_tps_pwm: CPU%u open pwm rc=%d\r\n", cpu, rc);
		ulmk_thread_exit();
	}
	board_console_printf(
		"smp_tps_pwm: client on CPU%u -> LED%u %c\r\n",
		cpu, led_ch + 1u,
		led_ch == PWM_CH_LED1 ? '+' : '-');

	for (;;) {
		ulmk_msg_t msg = { .label = MSG_READ_TPS, .words = { cpu } };

		rc = ulmk_ep_call(g_tps_ep, &msg);
		if (rc == ULMK_OK) {
			rc = apply_tps(&pwm, (uint8_t)led_ch, &msg, &duty);
		}
		if (rc != ULMK_OK) {
			board_console_printf(
				"smp_tps_pwm: CPU%u PWM%u update rc=%d\r\n",
				cpu, led_ch, rc);
		} else {
			board_console_printf(
				"smp_tps_pwm: CPU%u req TPS duty=%u set PWM%u=%u\r\n",
				cpu, msg.words[1], led_ch, duty);
		}
		if (board_timer_sleep_us_checked(PERIOD_US) != ULMK_OK) {
			board_console_puts("smp_tps_pwm: client sleep failed\r\n");
			ulmk_thread_exit();
		}
	}
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_thread_attr_t attr = { .caps = ULMK_CAP_NONE };
	ulmk_dev_t pwm;
	ulmk_tid_t tid;
	ulmk_ep_t ep;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts(
		"ulmk: smp_tps_pwm (CPU2 ADC TPS / CPU0+CPU1 PWM)\r\n");

	if (ulmk_cpu_id() != 0u) {
		board_console_puts("smp_tps_pwm: FAIL root not on CPU0\r\n");
		ulmk_thread_exit();
	}
	if ((uint32_t)ULMK_ARCH_NUM_CPU < 3u) {
		board_console_puts("smp_tps_pwm: FAIL NUM_CPU < 3\r\n");
		ulmk_thread_exit();
	}

	if (ulmk_device_open("/dev/pwm0", &pwm) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: open /dev/pwm0 failed\r\n");
		ulmk_thread_exit();
	}
	if (ulmk_pwm_config(&pwm, PWM_CH_LED1, PWM_FREQ_HZ, 0u) != ULMK_OK ||
	    ulmk_pwm_config(&pwm, PWM_CH_LED2, PWM_FREQ_HZ, 1000u) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: pwm_config failed\r\n");
		ulmk_thread_exit();
	}
	if (ulmk_pwm_enable(&pwm, PWM_CH_LED1, true) != ULMK_OK ||
	    ulmk_pwm_enable(&pwm, PWM_CH_LED2, true) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: pwm_enable failed\r\n");
		ulmk_thread_exit();
	}

	ep = ulmk_ep_create();
	if (ep == ULMK_EP_INVALID) {
		board_console_puts("smp_tps_pwm: ep_create failed\r\n");
		ulmk_thread_exit();
	}
	g_tps_ep = ep;

	attr.name       = "tps_srv2";
	attr.entry      = thr_tps_server;
	attr.arg        = (void *)(uintptr_t)ep;
	attr.priority   = 4u;
	attr.stack_size = 3072u;
	attr.privilege  = ULMK_PRIV_USER;
	attr.cpu        = 2u;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || ulmk_ep_grant(ep, tid) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: FAIL spawn server\r\n");
		ulmk_thread_exit();
	}

	attr.name       = "tbi_a0";
	attr.entry      = thr_client;
	attr.arg        = (void *)(uintptr_t)PWM_CH_LED1;
	attr.priority   = 5u;
	attr.stack_size = 2048u;
	attr.privilege  = ULMK_PRIV_USER;
	attr.cpu        = 0u;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || ulmk_ep_grant(ep, tid) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: FAIL spawn CPU0 client\r\n");
		ulmk_thread_exit();
	}

	attr.name       = "tbi_b1";
	attr.entry      = thr_client;
	attr.arg        = (void *)(uintptr_t)PWM_CH_LED2;
	attr.priority   = 5u;
	attr.stack_size = 2048u;
	attr.privilege  = ULMK_PRIV_USER;
	attr.cpu        = 1u;
	tid = ulmk_thread_create(&attr);
	if (tid == ULMK_TID_INVALID || ulmk_ep_grant(ep, tid) != ULMK_OK) {
		board_console_puts("smp_tps_pwm: FAIL spawn CPU1 client\r\n");
		ulmk_thread_exit();
	}

	board_console_puts("smp_tps_pwm: server+clients spawned\r\n");
	ulmk_thread_exit();
}
