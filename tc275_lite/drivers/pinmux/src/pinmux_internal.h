/* SPDX-License-Identifier: MIT */
#ifndef PINMUX_INTERNAL_H
#define PINMUX_INTERNAL_H

#include <ulmk/microkernel.h>
#include <pinmux.h>

#define PINMUX_MSG_CONFIG	1u
#define PINMUX_MSG_SET		2u
#define PINMUX_MSG_GET		3u

extern ulmk_ep_t g_pinmux_eps[];

static inline ulmk_msg_t pinmux_request(const pinmux_cfg_t *cfg)
{
	return (ulmk_msg_t){
		.label = PINMUX_MSG_CONFIG,
		.words = {
			((uint32_t)cfg->port << 8) | cfg->pin,
			cfg->dir, cfg->pull,
			cfg->alt | ((uint32_t)cfg->flags << 8)
		}
	};
}

static inline ulmk_msg_t pinmux_digital(uint32_t label, uint16_t pin, int value)
{
	return (ulmk_msg_t){ .label = label, .words = { pin, !!value } };
}

static inline ulmk_msg_t pinmux_reply(int status, int value)
{
	return (ulmk_msg_t){ .words = { (uint32_t)status, !!value } };
}

static inline int pinmux_result(const ulmk_msg_t *msg, int *value)
{
	int rc = (int32_t)msg->words[0];

	if (rc == ULMK_OK && value) {
		*value = (int)msg->words[1];
	}
	return rc;
}

static inline bool pinmux_decode(const ulmk_msg_t *msg, pinmux_cfg_t *cfg, int *value)
{
	if (msg->words[0] > UINT16_MAX || (uint8_t)msg->words[0] >= 16u) {
		return false;
	}
	cfg->port = (uint8_t)(msg->words[0] >> 8);
	cfg->pin = (uint8_t)msg->words[0];
	if (msg->label != PINMUX_MSG_CONFIG) {
		*value = !!msg->words[1];
		return msg->label == PINMUX_MSG_GET ||
		       (msg->label == PINMUX_MSG_SET && msg->words[1] <= 1u);
	}
	if (msg->words[1] > PINMUX_DIR_OUT || msg->words[2] > PINMUX_PULL_DOWN ||
	    (msg->words[3] & ~(7u | (PINMUX_F_OPENDRAIN << 8)))) {
		return false;
	}
	cfg->dir = (uint8_t)msg->words[1];
	cfg->pull = (uint8_t)msg->words[2];
	cfg->alt = (uint8_t)msg->words[3];
	cfg->flags = (uint8_t)(msg->words[3] >> 8);
	return cfg->dir == PINMUX_DIR_IN ? msg->words[3] == PINMUX_ALT_GPIO :
					  cfg->pull == PINMUX_PULL_NONE;
}

#endif /* PINMUX_INTERNAL_H */
