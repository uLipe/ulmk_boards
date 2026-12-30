#!/usr/bin/env bash
set -euo pipefail
TARGET="${1:-ulmk_kern_start}"
TIMEOUT_S="${2:-60}"
source "$(dirname "$0")/session.sh"
tc275_diagnostic -d2

docker run --rm --network host \
  -v "$ROOT/../../build/ulipe-tricore-tc275_lite:/elf:ro" \
  ulipe-microkernel:dev timeout "${TIMEOUT_S}" tricore-elf-gdb -batch /elf/ulmk \
  -ex "set remotetimeout ${TIMEOUT_S}" \
  -ex "target extended-remote :${ULMK_OCD_GDB_PORT:-3333}" \
  -ex 'monitor reset halt' \
  -ex 'info register pc' \
  -ex "break ${TARGET}" \
  -ex 'break ulmk_kern_trap_panic' \
  -ex 'continue' \
  -ex 'info register pc' \
  -ex 'bt 4'
