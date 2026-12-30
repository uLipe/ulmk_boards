# SPDX-License-Identifier: MIT
include ../drivers.mk

ULMK ?= /workspace
BUILD ?= build
BOARD := ../../tc275_lite
BASE := $(BOARD)/deps/illd_tc2x/src/TC27D/BaseSw
ILLD := $(BASE)/iLLD/TC27D/Tricore
TESTS := $(addprefix $(BUILD)/,can gpio scanner tps smp_can)
ifneq ($(wildcard $(CLASSES)/can/client.c),)
$(BUILD)/can: CPPFLAGS += -DULMK_USERSPACE_DRIVERS
$(BUILD)/can: CLIENT := $(CLASSES)/can/client.c
endif
$(BUILD)/scanner: CLIENT := $(CLASSES)/i2c/client.c
CPPFLAGS += -I$(BUILD) -I$(ULMK)/include -I$(BOARD) $(CLASS_INCLUDES) \
	$(foreach d,can gpio i2c adc pwm pinmux,-I$(BOARD)/drivers/$(d)/include) \
	-isystem $(BOARD)/deps -isystem $(ILLD) \
	-isystem $(BASE)/Infra/Sfr/TC27D/_Reg -isystem $(BASE)/Infra/Platform \
	-isystem $(BASE)/Infra/Platform/Tricore/Compilers -isystem $(BASE)/Service/CpuGeneric
CFLAGS += -std=c11 -O2 -Wall -Wextra -Werror -UNDEBUG -ffunction-sections -fdata-sections

.PHONY: all gen_config run clean
all: $(TESTS)

gen_config:
	python3 $(ULMK)/tools/gen_resources.py $(BOARD)/dts/board.dts $(BUILD)
	mkdir -p $(BUILD)/machine
	touch $(BUILD)/machine/cint.h

# Host builds exercise real SFRs and Std inlines, not CPU intrinsics.
CPPFLAGS += -DIFXCPU_INTRINSICS_H -include Cpu/Std/Ifx_Types.h
$(TESTS): gen_config
	$(CC) $(CPPFLAGS) $(CFLAGS) -I../ipc_codecs $(@F).c $(CLIENT) -Wl,--gc-sections -o $@

run: all
	@set -e; for test in $(TESTS); do "$$test"; done

clean:
	$(RM) $(TESTS) $(BUILD)/machine/cint.h $(BUILD)/ulmk/resources.h \
		$(BUILD)/resources.c $(BUILD)/resources.ld $(BUILD)/board.dtb
