# SPDX-License-Identifier: MIT
include ../drivers.mk

ULMK ?= /workspace
BUILD ?= build
TC := ../../tc275_lite
WL := ../../witte_linum
BASE := $(TC)/deps/illd_tc2x/src/TC27D/BaseSw
DEPS := $(WL)/deps
COMMON := $(foreach d,pwm i2c,$(addprefix $(CLASSES)/$(d)/,client.c server.c))
drivers = $(foreach d,pwm i2c,$(addprefix $(1)/drivers/$(d)/src/,client.c server.c hardware.c))
includes = -I$(ULMK)/include $(CLASS_INCLUDES) -I$(1) \
	$(foreach d,pwm i2c pinmux dma,-I$(1)/drivers/$(d)/include)
TC_FLAGS := $(call includes,$(TC)) -I$(BUILD)/tc \
	-isystem $(TC)/deps -isystem $(BASE)/iLLD/TC27D/Tricore \
	-isystem $(BASE)/Infra/Sfr/TC27D/_Reg -isystem $(BASE)/Infra/Platform \
	-isystem $(BASE)/Infra/Platform/Tricore/Compilers -isystem $(BASE)/Service/CpuGeneric
WL_FLAGS := $(call includes,$(WL)) -I$(BUILD)/wl \
	-isystem $(DEPS) -isystem $(DEPS)/cmsis_device_h7/Include \
	-isystem $(DEPS)/cmsis_core/Core/Include -isystem $(DEPS)/stm32h7xx_hal_driver/Inc
CFLAGS += -std=gnu11 -Wall -Wextra -Werror -UNDEBUG -ffunction-sections -fdata-sections
TARGET := -Os -ffreestanding -nostdlib -r
HOST := -O2 -no-pie -Wl,--gc-sections -idirafter ../linum_transfers

.PHONY: all gen_config cross run clean
all: cross $(BUILD)/tc275 $(BUILD)/linum

gen_config:
	python3 -B $(ULMK)/tools/gen_resources.py $(TC)/dts/board.dts $(BUILD)/tc
	python3 -B $(ULMK)/tools/gen_resources.py $(WL)/dts/board.dts $(BUILD)/wl

cross: gen_config
	tricore-elf-gcc $(CFLAGS) $(TARGET) -mcpu=tc27xx -I$(ULMK)/arch/tricore/include \
		$(TC_FLAGS) $(COMMON) $(call drivers,$(TC)) -o $(BUILD)/tc/drivers.o
	tricore-elf-size $(BUILD)/tc/drivers.o
	tricore-elf-nm -u $(BUILD)/tc/drivers.o
	arm-none-eabi-gcc $(CFLAGS) $(TARGET) -mthumb -mcpu=cortex-m7 \
		-I$(ULMK)/arch/arm/include $(WL_FLAGS) $(COMMON) $(call drivers,$(WL)) \
		-o $(BUILD)/wl/drivers.o
	arm-none-eabi-size $(BUILD)/wl/drivers.o
	arm-none-eabi-nm -u $(BUILD)/wl/drivers.o

$(BUILD)/tc275: gen_config
	mkdir -p $(BUILD)/tc/machine
	touch $(BUILD)/tc/machine/cint.h
	$(CC) $(CFLAGS) $(HOST) $(TC_FLAGS) -DIFXCPU_INTRINSICS_H -DTEST_TC275 \
		-include tc_intrinsics.h portable.c $(COMMON) $(call drivers,$(TC)) -o $@

$(BUILD)/linum: gen_config
	$(CC) $(CFLAGS) $(HOST) $(WL_FLAGS) portable.c $(COMMON) $(call drivers,$(WL)) -o $@

run: all
	$(BUILD)/tc275
	$(BUILD)/linum
	$(BUILD)/linum 100000

clean:
	$(RM) $(BUILD)/tc275 $(BUILD)/linum $(BUILD)/tc/machine/cint.h \
		$(foreach d,tc wl,$(addprefix $(BUILD)/$(d)/,drivers.o board.dtb \
			resources.c resources.ld ulmk/resources.h))
