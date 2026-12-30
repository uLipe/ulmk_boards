# SPDX-License-Identifier: MIT
OUT := /tmp/gpsr_unit
ULMK ?= /workspace
FLAGS := -std=c11 -Wall -Wextra -Werror -I. -I../include -I../src -I$(OUT) \
	-I$(ULMK)/include -I$(ULMK)/arch/tricore/include
SOURCES := test.c ../src/client.c ../src/server.c

.PHONY: all gen_config run clean
all: gen_config
	$(CC) $(FLAGS) $(SOURCES) -o $(OUT)/host
	$(CC) $(FLAGS) -DULMK_TRICORE_BOOT_CPU=2 $(SOURCES) -o $(OUT)/remote

gen_config:
	mkdir -p $(OUT)
	python3 $(ULMK)/tools/gen_resources.py ../../../dts/board.dts $(OUT)

run: all
	$(OUT)/host
	$(OUT)/remote

clean:
	rm -f $(OUT)/host $(OUT)/remote
