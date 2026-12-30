# SPDX-License-Identifier: MIT
include ../drivers.mk

ULMK ?= /workspace
BUILD ?= build
BOARD := ../../witte_linum
DEPS := $(BOARD)/deps
DRIVERS := $(BOARD)/drivers
SRCS := $(DRIVERS)/pinmux/src/hardware.c $(DRIVERS)/gpio/src/hardware.c
SRCS += $(DRIVERS)/uart/src/hardware.c $(DRIVERS)/pinmux/src/client.c
INCLUDES := -I$(BUILD) -I$(ULMK)/include -I$(BOARD) \
	$(foreach d,can gpio pinmux uart,-I$(DRIVERS)/$(d)/include) \
	-isystem $(DEPS) -isystem $(DEPS)/cmsis_device_h7/Include \
	-isystem $(DEPS)/cmsis_core/Core/Include -isystem $(DEPS)/stm32h7xx_hal_driver/Inc \
	-idirafter ../linum_transfers

.PHONY: all gen_config run clean
all: $(BUILD)/native
ifneq ($(wildcard $(CLASSES)/can/client.c),)
all: $(BUILD)/can
endif

gen_config:
	python3 -B $(ULMK)/tools/gen_resources.py $(BOARD)/dts/board.dts $(BUILD)

$(BUILD)/native: gen_config
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O2 -UNDEBUG -no-pie \
		$(INCLUDES) native.c $(SRCS) -o $@

$(BUILD)/can: gen_config
	python3 -B $(ULMK_USERSPACE_DRIVERS)/tools/gen_devices.py $(BUILD)/board.dtb \
		$(BUILD)/devices.inc can0 can1
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O2 -UNDEBUG -no-pie \
		$(INCLUDES) $(CLASS_INCLUDES) -DULMK_USERSPACE_DRIVERS \
		can.c $(CLASSES)/can/client.c -o $@

run: all
	$(BUILD)/native
ifneq ($(wildcard $(CLASSES)/can/client.c),)
	$(BUILD)/can
endif

clean:
	$(RM) $(BUILD)/native $(BUILD)/can $(BUILD)/board.dtb $(BUILD)/devices.inc $(BUILD)/resources.c \
		$(BUILD)/resources.ld $(BUILD)/ulmk/resources.h
