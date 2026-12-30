# SPDX-License-Identifier: MIT
ULMK ?= /workspace
BOARD := ../../witte_linum
DEPS := $(BOARD)/deps
BUILD ?= build
DRIVERS := $(BOARD)/drivers
SRCS := $(foreach d,dma qspi,$(addprefix $(DRIVERS)/$(d)/src/,client.c server.c hardware.c))
INCLUDES := -I$(BUILD) -I$(ULMK)/include -I$(BOARD) \
	$(foreach d,dma qspi pinmux,-I$(DRIVERS)/$(d)/include) \
	-isystem $(DEPS) -isystem $(DEPS)/cmsis_device_h7/Include \
	-isystem $(DEPS)/cmsis_core/Core/Include -isystem $(DEPS)/stm32h7xx_hal_driver/Inc
CFLAGS += -std=gnu11 -Wall -Wextra -Werror -UNDEBUG

.PHONY: all gen_config arm run clean
all: $(BUILD)/transfers arm

gen_config:
	python3 -B $(ULMK)/tools/gen_resources.py $(BOARD)/dts/board.dts $(BUILD)

# LL register accessors and the uLmk ABI use 32-bit bus addresses.
$(BUILD)/transfers: gen_config
	$(CC) $(CFLAGS) -O2 -no-pie -I. $(INCLUDES) transfers.c $(SRCS) -o $@

arm: gen_config
	arm-none-eabi-gcc $(CFLAGS) -Os -mthumb -mcpu=cortex-m7 -ffreestanding \
		-I$(ULMK)/arch/arm/include $(INCLUDES) -nostdlib -r $(SRCS) -o $(BUILD)/drivers.o
	arm-none-eabi-size $(BUILD)/drivers.o

run: all
	$(BUILD)/transfers

clean:
	$(RM) $(BUILD)/transfers $(BUILD)/drivers.o $(BUILD)/board.dtb \
		$(BUILD)/resources.c $(BUILD)/ulmk/resources.h
