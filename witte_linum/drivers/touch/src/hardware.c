/* SPDX-License-Identifier: MIT */
#include <i2c.h>
#include <pinmux.h>
#include "board_ll.h"
#include "stm32h7xx_ll_exti.h"
#include "../../common/_gpio_port.h"
#include "_hardware.h"

#define FT5X06_REG_TD_STATUS	0x02u

_Static_assert(ULMK_BOARD_TOUCH_INT_PORT == LL_SYSCFG_EXTI_PORTH &&
	       ULMK_BOARD_TOUCH_INT_PIN == 9u, "FT5446 must use PH9");

static int touch_exti_ack(void)
{
	LL_EXTI_ClearFlag_0_31(LL_EXTI_LINE_9);
	return ulmk_irq_ack(ULMK_BOARD_IRQ_TOUCH_EXTI);
}

int touch_hw_init(void *ctx)
{
	struct touch_hw *hw = ctx;
	pinmux_cfg_t cfg = {
		.port = ULMK_BOARD_TOUCH_INT_PORT,
		.pin = ULMK_BOARD_TOUCH_INT_PIN,
		.dir = PINMUX_DIR_IN,
		.pull = PINMUX_PULL_UP,
		.alt = PINMUX_ALT_GPIO,
	};
	struct gpio_ports ports = {0};
	uint32_t rw = ULMK_PERM_READ | ULMK_PERM_WRITE;
	int rc;

	rc = pinmux_config(0u, &cfg);
	if (rc != ULMK_OK) {
		return rc;
	}
	hw->int_gpio = gpio_port(&ports, cfg.port);
	if (!hw->int_gpio || !ulmk_mem_map_resource(ULMK_RESOURCE_ID_EXTI, rw) ||
	    !ulmk_mem_map_resource(ULMK_RESOURCE_ID_SYSCFG, rw)) {
		return ULMK_ENOMEM;
	}
	LL_EXTI_DisableIT_0_31(LL_EXTI_LINE_9);
	LL_SYSCFG_SetEXTISource(LL_SYSCFG_EXTI_PORTH, LL_SYSCFG_EXTI_LINE9);
	LL_EXTI_EnableFallingTrig_0_31(LL_EXTI_LINE_9);
	return touch_exti_ack();
}

int touch_hw_wait(void *ctx, uint32_t timeout_ms)
{
	struct touch_hw *hw = ctx;
	uint32_t bits;
	int rc;
	int ack;

	/* Preserve a falling edge latched between the previous read and WAIT. */
	LL_EXTI_EnableIT_0_31(LL_EXTI_LINE_9);
	if (timeout_ms == 0u) {
		rc = ulmk_notif_wait(hw->notif, 1u << TOUCH_NOTIF_EXTI, &bits);
	} else {
		rc = ulmk_notif_wait_timeout(hw->notif, 1u << TOUCH_NOTIF_EXTI,
					     &bits, timeout_ms);
	}
	LL_EXTI_DisableIT_0_31(LL_EXTI_LINE_9);
	ack = touch_exti_ack();
	return rc == ULMK_OK ? ack : rc;
}

int touch_hw_sample(void *ctx, bool poll, uint16_t *x, uint16_t *y)
{
	struct touch_hw *hw = ctx;
	uint8_t reg = FT5X06_REG_TD_STATUS;
	uint8_t buf[7];
	int rc;

	if (poll && LL_GPIO_IsInputPinSet(hw->int_gpio, LL_GPIO_PIN_9)) {
		return 0;
	}
	rc = i2c_writeread(0u, ULMK_BOARD_TOUCH_ADDR7, &reg, 1u, buf, sizeof(buf));
	if (rc != ULMK_OK) {
		return rc;
	}
	if (!(buf[0] & 0x0fu)) {
		return 0;
	}
	/* Native landscape: raw axes match LTDC 1024×600 (no swap-xy). */
	*x = (uint16_t)(((buf[1] & 0x0fu) << 8) | buf[2]);
	*y = (uint16_t)(((buf[3] & 0x0fu) << 8) | buf[4]);
	return 1;
}
