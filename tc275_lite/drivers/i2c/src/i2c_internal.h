/* SPDX-License-Identifier: MIT */
#ifndef I2C_INTERNAL_H
#define I2C_INTERNAL_H

#include <i2c.h>
#include <i2c/_protocol.h>

#define I2C_XFER_MAX	8u

_Static_assert(I2C_MAX == I2C_CONTROLLERS, "check I2C controller count");
_Static_assert(I2C_XFER_MAX <= I2C_INLINE_MAX, "I2C transfer exceeds IPC payload");

#endif
