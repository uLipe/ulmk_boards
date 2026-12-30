#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic

docker run --rm --network host -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" ulipe-microkernel:dev \
  timeout 50 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 20' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'break ulmk_kern_trap_panic' \
  -ex 'break asclin_uart_init' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'finish' \
  -ex 'info register pc' \
  -ex 'bt 8' \
  -ex 'x/wx 0x70007b00'
