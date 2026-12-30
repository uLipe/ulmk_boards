/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <input/_protocol.h>
#include <touch.h>

static int touch_call(uint8_t n, ulmk_msg_t *msg)
{
	ulmk_ep_t ep = touch_ep();

	if (n >= TOUCH_MAX) {
		return ULMK_EINVAL;
	}
	return ep == ULMK_EP_INVALID ? ULMK_ESRCH : ulmk_ep_call(ep, msg);
}

int touch_wait(uint8_t n, uint32_t timeout_ms)
{
	ulmk_msg_t msg = input_request(INPUT_MSG_WAIT, timeout_ms);
	int rc = touch_call(n, &msg);

	return rc == ULMK_OK ? input_status(&msg) : rc;
}

static int read_pointer(uint8_t n, uint16_t *x, uint16_t *y, bool poll)
{
	ulmk_msg_t msg = input_request(poll ? INPUT_MSG_POLL : INPUT_MSG_READ, 0u);
	struct input_sample sample;
	int rc;

	if (!x || !y) {
		return ULMK_EINVAL;
	}
	rc = touch_call(n, &msg);
	if (rc != ULMK_OK) {
		return rc;
	}
	rc = input_unpack_sample(&msg, poll, &sample);
	if (rc != ULMK_OK || sample.key_code) {
		return rc != ULMK_OK ? rc : ULMK_EINVAL;
	}
	if (sample.pressed) {
		*x = sample.x;
		*y = sample.y;
	}
	return poll ? sample.pressed : ULMK_OK;
}

int touch_read_xy(uint8_t n, uint16_t *x, uint16_t *y)
{
	return read_pointer(n, x, y, false);
}

int touch_poll(uint8_t n, uint16_t *x, uint16_t *y)
{
	return read_pointer(n, x, y, true);
}
