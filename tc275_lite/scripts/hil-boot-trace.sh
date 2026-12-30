#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic

docker run --rm --network host \
  -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" \
  ulipe-microkernel:dev timeout 45 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 45' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'break ulmk_kern_start' \
  -ex 'break ulmk_board_init' \
  -ex 'break ulmk_arch_init' \
  -ex 'break ulmk_kern_main' \
  -ex 'break ulmk_root_thread' \
  -ex 'break ulmk_kern_trap_panic' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'continue' \
  -ex 'info register pc'
