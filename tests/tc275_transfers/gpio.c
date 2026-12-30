/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <ulmk/microkernel.h>
#include <Scu/Std/IfxScuEru.h>

/* Execute the vendor ERU code on a RAM register bank. */
static Ifx_SCU scu;
#undef MODULE_SCU
#undef SCU_FMR
#define MODULE_SCU scu
#define SCU_FMR scu.FMR
#include <Scu/Std/IfxScuEru.c>

static uint32_t signals[6];
static unsigned int acks;

static int signal_bits(ulmk_notif_t n, uint32_t bits)
{
	if (n >= 6u) {
		return ULMK_EINVAL;
	}
	signals[n] |= bits;
	return ULMK_OK;
}

static int ack(uint8_t srpn)
{
	assert(srpn == 9u && scu.FMR.U == (1u << 16));
	/* P10.2 latched on channel 2 during the masked interval. */
	scu.EIFR.U = 1u << 2;
	acks++;
	return ULMK_OK;
}

#include "_startup.h"
#define ulmk_notif_signal signal_bits
#define ulmk_irq_ack ack
#include <gpio/server.c>
#include <drivers/gpio/src/hardware.c>
#include <drivers/gpio/src/server.c>

static int do_subscribe(struct gpio_state *state, uint16_t pin, uint32_t edges,
			ulmk_notif_t notif, uint32_t bit)
{
	struct gpio_request req = {
		.pin = pin, .arg = edges, .extra = notif, .bit = bit,
	};

	return subscribe(state, &req);
}

static ulmk_tid_t init(void)
{
	return gpio_init(0u);
}

int main(void)
{
	struct gpio_state inst = { .args = &g_gpio[0] };
	uint16_t first = GPIO_PIN(15, 4);
	uint16_t other = GPIO_PIN(10, 7);
	uint32_t before;

	expected_irq = 9u;
	expected_src = 0xf0038cd4u;
	expected_resources = 1u << 23;
	check_startup(init, g_gpio_eps);

	assert(inst.args->irq == &gpio_eru && inst.args->irq_notif == 3u);
	assert(do_subscribe(&inst, GPIO_PIN(0, 7), GPIO_EVT_BOTH, 1, 0) == ULMK_ENOTSUP);
	assert(do_subscribe(&inst, first, GPIO_EVT_FALLING, 1, 31) == ULMK_OK);
	assert(scu.EICR[0].B.EXIS0 == 0 && scu.EICR[0].B.FEN0 == 1);
	before = scu.EICR[0].U;
	scu.FMR.U = 0u;
	scu.EIFR.U = 1u;
	assert(do_subscribe(&inst, other, GPIO_EVT_BOTH, 2, 7) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, GPIO_EVT_RISING, 2, 7) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, 4, 2, 7) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, GPIO_EVT_FALLING, 2, 32) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, GPIO_EVT_FALLING, 0, 0) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, GPIO_EVT_FALLING, 9, 0) == ULMK_EINVAL);
	assert(do_subscribe(&inst, first, GPIO_EVT_FALLING, 2, 7) == ULMK_OK);
	assert(scu.EICR[0].U == before && scu.FMR.U == 0u);
	assert(do_subscribe(&inst, GPIO_PIN(10, 2), GPIO_EVT_BOTH, 3, 1) == ULMK_OK);
	assert(do_subscribe(&inst, GPIO_PIN(10, 3), GPIO_EVT_RISING, 4, 2) == ULMK_OK);
	scu.FMR.U = 0u;
	assert(do_subscribe(&inst, GPIO_PIN(14, 3), GPIO_EVT_BOTH, 5, 0) == ULMK_ENOMEM);
	assert(scu.EICR[0].U == before && scu.FMR.U == 0u);
	handle_irq(&inst);
	assert(inst.irq_status == ULMK_OK && acks == 1);
	assert(signals[1] == 0x80000000u && signals[2] == 0x80u);
	assert(signals[3] == 2u && !(signals[4] | signals[5]));

	inst = (struct gpio_state){ .args = &g_gpio[0] };
	assert(do_subscribe(&inst, other, GPIO_EVT_RISING, 1, 0) == ULMK_OK);
	assert(scu.EICR[0].B.EXIS0 == 2 && scu.EICR[0].B.REN0 == 1);
	assert(do_subscribe(&inst, first, GPIO_EVT_RISING, 2, 1) == ULMK_EINVAL);
	assert(scu.EICR[0].B.EXIS0 == 2);
	puts("GPIO ERU: PASS");
	return 0;
}
