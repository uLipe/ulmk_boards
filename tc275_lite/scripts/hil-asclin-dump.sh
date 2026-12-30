#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic

docker run --rm --network host -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" ulipe-microkernel:dev \
  timeout 40 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 20' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'break asclin_uart_init' \
  -ex 'continue' \
  -ex 'finish' \
  -ex 'x/1wx 0xF0000618' \
  -ex 'x/1wx 0xF000064C' \
  -ex 'x/1wx 0xF0000620' \
  -ex 'x/wx &g_ulmk_board_hil_scratch'
