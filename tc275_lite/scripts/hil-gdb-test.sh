#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic -d2

docker run --rm --network host \
  -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" \
  ulipe-microkernel:dev timeout 40 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 40' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'info register pc' \
  -ex 'break ulmk_kern_start' \
  -ex 'break ulmk_root_thread' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'bt 3' 2>&1 | tee "$tc275_tmp/gdb.log"
echo GDB_EXIT:$?
grep -iE 'breakpoint|halt|TR_EVT|hw breakpoint|Target.*halt|resumed' "$tc275_tmp/openocd.log" | tail -30
