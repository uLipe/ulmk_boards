#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=/dev/null
source "${ROOT}/hil-config.sh"
export ULMK_HIL_BREAK_DONE="${ULMK_HIL_BREAK_DONE:-silicon_destroy_waiters_done}"
exec bash "$SCRIPTS/hil-ramlog.sh" \
	"${1:-/home/ulipe/fun/build/ulipe-tricore-tc275_lite/ulmk}" \
	"${HIL_DESTROY_WAITERS_EXPECT:-SILICON_DESTROY_WAITERS: PASS}" \
	"SILICON_DESTROY_WAITERS: FAIL"
