# SPDX-License-Identifier: MIT
ULMK ?= ../../../ulmk
BUILD ?= build
BOARDS := ../..
TC := $(BOARDS)/tc275_lite
P4 := $(BOARDS)/esp32p4_ev_function
WL := $(BOARDS)/witte_linum
TESTS := $(BUILD)/tc275 $(BUILD)/p4 $(BUILD)/witte
CPPFLAGS += -I. -I$(BUILD) -I$(ULMK)/include
CFLAGS += -std=c11 -O2 -Wall -Wextra -Werror -UNDEBUG

.PHONY: all gen_config run clean
all: $(TESTS)

# The tests do not use generated device-tree addresses.
gen_config: $(BUILD)/ulmk/resources.h
$(BUILD)/ulmk/resources.h:
	mkdir -p $(@D)
	touch $@

$(BUILD)/tc275: BOARD := $(TC)
$(BUILD)/tc275: DRIVERS := can i2c
$(BUILD)/tc275: tc275.c
$(BUILD)/p4: BOARD := $(P4)
$(BUILD)/p4: DRIVERS := spi
$(BUILD)/p4: p4.c
$(BUILD)/witte: BOARD := $(WL)
$(BUILD)/witte: DRIVERS := i2c dma
$(BUILD)/witte: CPPFLAGS += -I$(WL)/drivers/pinmux/include -I$(WL)/drivers/pinmux/src
$(BUILD)/witte: witte.c

$(TESTS): gen_config
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BOARD) \
		$(foreach d,$(DRIVERS),-I$(BOARD)/drivers/$(d)/include \
			-I$(BOARD)/drivers/$(d)/src) \
		$(@F).c $(foreach d,$(DRIVERS),$(BOARD)/drivers/$(d)/src/client.c) \
		-o $@

run: all
	@set -e; for test in $(TESTS); do "$$test"; done

clean:
	$(RM) $(TESTS) $(BUILD)/ulmk/resources.h
