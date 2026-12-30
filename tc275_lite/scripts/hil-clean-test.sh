#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic -d3

docker run --rm --network host \
  -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" \
  ulipe-microkernel:dev timeout 30 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 30' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'info register pc' \
  -ex 'monitor mdw 0xF881F000 4' \
  -ex 'break ulmk_root_thread' \
  -ex 'continue' \
  -ex 'info register pc' 2>&1
tail -40 "$tc275_tmp/openocd.log"
