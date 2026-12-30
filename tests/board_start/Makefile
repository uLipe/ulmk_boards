# SPDX-License-Identifier: MIT
ULMK ?= ../../../ulmk
BUILD ?= build
TC := ../../tc275_lite
WL := ../../witte_linum
BS := $(TC)/deps/illd_tc2x/src/TC27D/BaseSw
CPPFLAGS += -I$(ULMK)/include -idirafter ../ipc_codecs
CFLAGS += -std=gnu11 -O2 -Wall -Wextra -Werror -UNDEBUG
TC_TESTS := $(BUILD)/tc275 $(BUILD)/tc275_smp $(BUILD)/tc275_amp
TESTS := $(TC_TESTS) $(BUILD)/linum
GENERATED := board.dtb resources.c resources.ld ulmk/resources.h

.PHONY: all gen_config run clean
all: $(TESTS)

gen_config:
	python3 $(ULMK)/tools/gen_resources.py $(TC)/dts/board.dts $(BUILD)/tc
	python3 $(ULMK)/tools/gen_resources.py $(WL)/dts/board.dts $(BUILD)/wl

$(BUILD)/tc275 $(BUILD)/tc275_amp: CPPFLAGS += -DULMK_CONFIG_ENABLE_SMP=0
$(BUILD)/tc275_smp: CPPFLAGS += -DULMK_CONFIG_ENABLE_SMP=1
$(BUILD)/tc275_amp: CPPFLAGS += -DULMK_BOARD_AMP_HOST=1
$(TC_TESTS): tc275.c gen_config
	$(CC) $(CFLAGS) $(CPPFLAGS) -I$(BUILD)/tc -I$(TC) -I$(TC)/deps \
		-I$(TC)/drivers/gpio/include -I$(TC)/drivers/pinmux/include \
		-isystem $(BS)/iLLD/TC27D/Tricore -isystem $(BS)/Infra/Sfr/TC27D/_Reg \
		$< -o $@

$(BUILD)/linum: linum.c gen_config
	$(CC) $(CFLAGS) $(CPPFLAGS) -I$(BUILD)/wl -I$(WL) -I$(WL)/deps \
		-isystem $(WL)/deps/cmsis_device_h7/Include \
		-isystem $(WL)/deps/cmsis_core/Core/Include \
		-isystem $(WL)/deps/stm32h7xx_hal_driver/Inc $< -o $@

run: all
	@set -e; for test in $(TESTS); do timeout 5 "$$test"; done

clean:
	$(RM) $(TESTS)
	$(RM) $(foreach d,tc wl,$(addprefix $(BUILD)/$(d)/,$(GENERATED)))
