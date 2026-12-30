# SPDX-License-Identifier: MIT
# docker run --rm -v "$PWD:/ulmk_boards" -w /ulmk_boards --network none \
#   ulipe-microkernel:dev make -C tests/hil_sessions run
.PHONY: all gen_config run clean

all: run

# Only temporary fixtures; no firmware configuration or build products.
gen_config clean:
	@:

run: gen_config
	python3 -B test_sessions.py
