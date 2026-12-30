/* SPDX-License-Identifier: MIT */
#include "i2c_internal.h"
#include "_hardware.h"
#include "_server.h"

struct i2c_instance {
	struct i2c_bus bus;
	ulmk_ep_t ep;
};

ulmk_ep_t g_i2c_eps[I2C_MAX] __attribute__((section(".user_bss")));
static struct i2c_instance instances[I2C_MAX] __attribute__((section(".user_bss")));

static void dispatch(struct i2c_bus *bus, const ulmk_msg_t *msg, ulmk_msg_t *reply)
{
	struct i2c_request req;
	int rc;

	rc = i2c_unpack_request(msg, &req);
	if (rc == ULMK_OK && (req.wlen || !req.rlen)) {
		rc = i2c_hw_phase(bus, req.addr7, req.data, req.wlen, false);
	}
	if (rc == ULMK_OK && req.rlen) {
		rc = i2c_hw_phase(bus, req.addr7, req.data, req.rlen, true);
	}
	i2c_pack_reply(reply, rc, &req);
}

static void i2c_server(void *arg)
{
	struct i2c_instance *inst = arg;
	ulmk_msg_t msg;
	ulmk_tid_t sender;
	bool ready = false;

	for (;;) {
		ulmk_msg_t reply;

		if (ulmk_ep_recv(inst->ep, &msg, &sender) != ULMK_OK) {
			continue;
		}
		if (!ready) {
			int rc = i2c_hw_init(&inst->bus);

			i2c_pack_status(&reply, rc);
			ready = rc == ULMK_OK;
		} else {
			dispatch(&inst->bus, &msg, &reply);
		}
		if (ulmk_ep_reply(sender, &reply) != ULMK_OK) {
			continue;
		}
	}
}

static int prepare_irq(struct i2c_bus *bus, uint8_t irq, uintptr_t src)
{
	int rc;

	/* A bound notification has no unbind syscall. Reuse it on root retry. */
	if (bus->notif == ULMK_NOTIF_INVALID) {
		bus->notif = ulmk_notif_create();
		if (bus->notif == ULMK_NOTIF_INVALID) {
			return ULMK_ENOMEM;
		}
		rc = ulmk_irq_bind_hw(irq, bus->notif, 0u, src);
		if (rc != ULMK_OK) {
			(void)ulmk_notif_destroy(bus->notif);
			bus->notif = ULMK_NOTIF_INVALID;
			return rc;
		}
		bus->irq = irq;
	}
	return ulmk_irq_enable(irq);
}

ulmk_tid_t i2c_spawn(ulmk_thread_attr_t *attr, uint8_t n, uint32_t bitrate_hz,
		      uint8_t irq, uintptr_t src)
{
	ulmk_msg_t ready = {0};
	struct i2c_instance *inst;
	ulmk_tid_t tid;

	if (n >= I2C_MAX || g_i2c_eps[n] != ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	inst = &instances[n];
	inst->ep = ulmk_ep_create();
	if (inst->ep == ULMK_EP_INVALID) {
		return ULMK_TID_INVALID;
	}
	if (prepare_irq(&inst->bus, irq, src) != ULMK_OK) {
		goto fail;
	}
	inst->bus.bitrate_hz = bitrate_hz;
	attr->name = "i2c";
	attr->entry = i2c_server;
	attr->arg = inst;
	attr->privilege = ULMK_PRIV_DRIVER;
	attr->caps = ULMK_CAP_MAP_PERIPH | ULMK_CAP_IRQ;
	tid = ulmk_thread_create(attr);
	if (tid != ULMK_TID_INVALID && (int32_t)tid != ULMK_EPERM) {
		/* Publish only after mapping, pinmux and backend preparation. */
		if (ulmk_ep_call_timeout(inst->ep, &ready, 100u) == ULMK_OK &&
		    i2c_status(&ready) == ULMK_OK) {
			g_i2c_eps[n] = inst->ep;
			return tid;
		}
		(void)ulmk_thread_kill(tid);
	}
	(void)ulmk_irq_disable(irq);
fail:
	(void)ulmk_ep_destroy(inst->ep);
	return ULMK_TID_INVALID;
}
