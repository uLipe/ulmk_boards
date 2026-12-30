# SPDX-License-Identifier: MIT
AMP ?= /amp
OUT := /tmp/tc275_amp_unit
FLAGS := -std=c11 -O2 -Wall -Wextra -Werror -I$(AMP)/include

.PHONY: all gen_config run clean
all: gen_config
	$(CC) $(CFLAGS) $(FLAGS) test.c $(AMP)/core/message.c \
		$(AMP)/core/virtio/virtqueue.c -o $(OUT)/test

gen_config:
	mkdir -p $(OUT)

run: all
	$(OUT)/test

clean:
	rm -f $(OUT)/test
