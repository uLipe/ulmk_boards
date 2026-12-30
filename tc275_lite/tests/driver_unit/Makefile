# SPDX-License-Identifier: MIT
ULMK ?= /workspace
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
	$(addprefix -isystem ,$(VENDOR)) -include mock.h

.PHONY: all gen_config run clean
all: gen_config
	$(CC) $(CFLAGS) $(FLAGS) test.c $(foreach d,pinmux asclin adc,\
		$(DRV)/$(d)/src/client.c $(DRV)/$(d)/src/server.c) -o $(OUT)/test

gen_config:
	mkdir -p $(OUT)
	python3 $(ULMK)/tools/gen_resources.py $(BSP)/dts/board.dts $(OUT)

run: all
	$(OUT)/test

clean:
	rm -f $(OUT)/test
