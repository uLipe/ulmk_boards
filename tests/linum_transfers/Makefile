# SPDX-License-Identifier: MIT
include ../drivers.mk

ULMK ?= /workspace
BOARD := ../../witte_linum
DEPS := $(BOARD)/deps
BUILD ?= build
DRIVERS := $(BOARD)/drivers
MANAGER := $(ULMK_USERSPACE_DRIVERS)/manager
SRCS := $(foreach d,dma qspi,$(addprefix $(DRIVERS)/$(d)/src/,server.c hardware.c)) \
	$(DRIVERS)/qspi/src/client.c $(SERVICES)/dma/client.c $(SERVICES)/dma/server.c \
	$(addprefix $(MANAGER)/,client.c registry.c bootstrap.c serve.c)
INCLUDES := -I$(BUILD) -I$(ULMK)/include -I$(BOARD) $(CLASS_INCLUDES) \
	$(foreach d,dma qspi pinmux,-I$(DRIVERS)/$(d)/include) \
	-isystem $(DEPS) -isystem $(DEPS)/cmsis_device_h7/Include \
	-isystem $(DEPS)/cmsis_core/Core/Include -isystem $(DEPS)/stm32h7xx_hal_driver/Inc
CFLAGS += -std=gnu11 -Wall -Wextra -Werror -UNDEBUG

.PHONY: all gen_config arm run clean
all: $(BUILD)/transfers arm

gen_config:
	python3 -B $(ULMK)/tools/gen_resources.py $(BOARD)/dts/board.dts $(BUILD)
	python3 -B $(ULMK_USERSPACE_DRIVERS)/tools/gen_devices.py $(BUILD)/board.dtb \
		$(BUILD)/devices.inc qspi0 --bindings base=NONE qspi=CUSTOM

# LL register accessors and the uLmk ABI use 32-bit bus addresses.
$(BUILD)/transfers: gen_config
	$(CC) $(CFLAGS) -O2 -no-pie -I. $(INCLUDES) transfers.c $(SRCS) -o $@

arm: gen_config
	arm-none-eabi-gcc $(CFLAGS) -Os -mthumb -mcpu=cortex-m7 -ffreestanding \
		-I$(ULMK)/arch/arm/include $(INCLUDES) -nostdlib -r $(SRCS) -o $(BUILD)/drivers.o
	arm-none-eabi-size $(BUILD)/drivers.o

run: all
	$(BUILD)/transfers
	$(BUILD)/transfers profile

clean:
	$(RM) $(BUILD)/transfers $(BUILD)/drivers.o $(BUILD)/board.dtb \
		$(BUILD)/resources.c $(BUILD)/resources.ld $(BUILD)/ulmk/resources.h \
		$(BUILD)/devices.inc
