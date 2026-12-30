#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/session.sh"
tc275_diagnostic

docker run --rm --network host -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" ulipe-microkernel:dev \
  timeout 15 tricore-elf-gdb -batch /elf/ulmk \
  -ex 'set remotetimeout 15' \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'info register pc' \
  -ex 'break *0xa0000030' \
  -ex 'continue' \
  -ex 'info register pc' 2>&1
