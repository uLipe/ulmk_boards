/* SPDX-License-Identifier: MIT */
/*
 * gpio_led_notify — poll Button1 (P00.7) and toggle LED1/LED2.
 */

#include <stdint.h>
#include <ulmk/gpio.h>
#include <ulmk/input.h>
#include "board_config.h"
#include "board_console.h"
#include "board_timer.h"

#define ACTIVE_LOW(name) (ULMK_GPIO_PIN(ULMK_BOARD_##name##_PORT, \
					ULMK_BOARD_##name##_PIN) | ULMK_GPIO_ACTIVE_LOW)
#define POLL_US		20000u

static int set_leds(ulmk_dev_t *dev, int led1_on)
{
	int rc = ulmk_gpio_set(dev, ACTIVE_LOW(LED1), led1_on);

	return rc == ULMK_OK ? ulmk_gpio_set(dev, ACTIVE_LOW(LED2), !led1_on) : rc;
}

static int read_button(ulmk_input_t *input, int *pressed)
{
	ulmk_input_event_t event;
	int level;
	int rc;

	rc = ulmk_input_read(input, &event);
	if (rc <= 0) {
		return rc;
	}
	if (event.type != ULMK_INPUT_KEY || event.code != ULMK_INPUT_KEY_ENTER) {
		return ULMK_EINVAL;
	}
	level = event.value;
	rc = ulmk_input_read(input, &event);
	if (rc != 1 || event.type != ULMK_INPUT_SYNC) {
		return rc < 0 ? rc : ULMK_EINVAL;
	}
	*pressed = level;
	return ULMK_OK;
}

void ulmk_root_thread(const ulmk_boot_info_t *info)
{
	ulmk_input_t input = {0};
	ulmk_input_button_t button = { .code = ULMK_INPUT_KEY_ENTER };
	ulmk_input_event_t report[2];
	ulmk_dev_t dev;
	int pressed = 0;
	int led1_on = 1;
	int rc;

	if (ulmk_device_manager_init(info) != ULMK_OK) {
		ulmk_thread_exit();
	}

	board_console_puts("\r\n");
	board_console_puts("ulmk: gpio_led_notify - poll Button1, toggle LEDs\r\n");

	if (ulmk_device_open("/dev/gpio0", &dev) != ULMK_OK ||
	    ulmk_device_open("/dev/input0", &input.dev) != ULMK_OK ||
	    set_leds(&dev, led1_on) != ULMK_OK ||
	    read_button(&input, &pressed) != ULMK_OK) {
		board_console_puts("gpio_led_notify: setup failed\r\n");
		ulmk_thread_exit();
	}

	button.pressed = pressed;
	board_console_puts("gpio_led_notify: ready (press Button1)\r\n");

	for (;;) {
		if (board_timer_sleep_us_checked(POLL_US) != ULMK_OK) {
			ulmk_thread_exit();
		}
		rc = read_button(&input, &pressed);
		if (rc != ULMK_OK) {
			button.changing = 0u;
			continue;
		}
		rc = ulmk_input_button_sample(&button, pressed, report);
		if (rc < 0) {
			board_console_puts("gpio_led_notify: invalid sample\r\n");
			ulmk_thread_exit();
		}
		if (rc == 2 && report[0].value) {
			led1_on = !led1_on;
			if (set_leds(&dev, led1_on) != ULMK_OK) {
				board_console_puts("gpio_led_notify: LED write failed\r\n");
				ulmk_thread_exit();
			}
			board_console_puts(led1_on ? "gpio_led_notify: LED1 on LED2 off\r\n" :
					   "gpio_led_notify: LED1 off LED2 on\r\n");
		}
	}
}
