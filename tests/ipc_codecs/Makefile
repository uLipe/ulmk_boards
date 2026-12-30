# SPDX-License-Identifier: MIT
include ../drivers.mk

ULMK ?= ../../../ulmk
BUILD ?= build
BOARDS := ../..
TC := $(BOARDS)/tc275_lite
WL := $(BOARDS)/witte_linum
TESTS := $(BUILD)/tc275 $(BUILD)/witte
CPPFLAGS += -I. -I$(BUILD) -I$(ULMK)/include $(CLASS_INCLUDES)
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
$(BUILD)/witte: BOARD := $(WL)
$(BUILD)/witte: DRIVERS := i2c
$(BUILD)/witte: EXTRA := $(SERVICES)/dma/client.c
$(BUILD)/witte: CPPFLAGS += -I$(WL)/drivers/dma/include
$(BUILD)/witte: CPPFLAGS += -I$(WL)/drivers/pinmux/include
$(BUILD)/witte: witte.c

$(TESTS): gen_config
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BOARD) \
		$(foreach d,$(DRIVERS),-I$(BOARD)/drivers/$(d)/include \
			-I$(BOARD)/drivers/$(d)/src) \
		$(@F).c $(foreach d,$(DRIVERS),$(BOARD)/drivers/$(d)/src/client.c) $(EXTRA) \
		-o $@

run: all
	@set -e; for test in $(TESTS); do "$$test"; done

clean:
	$(RM) $(TESTS) $(BUILD)/ulmk/resources.h
