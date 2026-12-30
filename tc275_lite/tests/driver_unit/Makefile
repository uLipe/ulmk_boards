# SPDX-License-Identifier: MIT
ULMK ?= /workspace
ULMK_USERSPACE_DRIVERS ?= $(ULMK)/../ulmk_userspace_drivers
include ../../../tests/drivers.mk
OUT := /tmp/tc275_driver_unit
BSP := ../..
DRV := $(BSP)/drivers
DEPS := $(BSP)/deps
BS := $(DEPS)/illd_tc2x/src/TC27D/BaseSw
VENDOR := $(DEPS) $(BS)/iLLD/TC27D/Tricore $(BS)/Infra/Sfr/TC27D/_Reg \
	$(BS)/Infra/Platform $(BS)/Infra/Platform/Tricore/Compilers $(BS)/Service/CpuGeneric
FLAGS := -std=gnu11 -Wall -Wextra -Werror -O2 -no-pie -I$(OUT) -I$(DRV)/gpsr/tests \
	-I$(ULMK)/include -I$(ULMK)/arch/tricore/include -I$(BSP) \
	-I$(DRV)/pinmux/include -I$(DRV)/asclin/include -I$(DRV)/adc/include \
	$(CLASS_INCLUDES) $(addprefix -isystem ,$(VENDOR)) -include mock.h
SOURCES := $(foreach d,pinmux asclin adc,$(DRV)/$(d)/src/server.c $(DRV)/$(d)/src/hardware.c)
SOURCES += $(DRV)/adc/src/client.c $(DRV)/asclin/src/client.c
SOURCES += $(SERVICES)/pinmux/client.c $(SERVICES)/pinmux/server.c
SOURCES += $(CLASSES)/uart/server.c $(CLASSES)/adc/server.c

.PHONY: all gen_config run clean
all: gen_config
	$(CC) $(CFLAGS) $(FLAGS) test.c $(SOURCES) -o $(OUT)/test

gen_config:
	mkdir -p $(OUT)
	python3 $(ULMK)/tools/gen_resources.py $(BSP)/dts/board.dts $(OUT)

run: all
	$(OUT)/test

clean:
	rm -f $(OUT)/test
