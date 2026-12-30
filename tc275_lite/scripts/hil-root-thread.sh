#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic -d2

docker run --rm --network host \
  -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" \
  ulipe-microkernel:dev timeout 60 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 60' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'break ulmk_kern_trap_panic' \
  -ex 'break ulmk_root_thread' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'bt 4' 2>&1
