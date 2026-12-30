#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Invoked by the silicon shims after hil-config.sh.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/scripts/session.sh"
elf="${1:?elf}"
expect="${2:?expect string}"
fail="${3:-}"
decoder="$ULMK_ROOT/tools/hil/decode_gdb_console.py"
[[ -r $decoder ]] || { echo "missing RAM decoder; set ULMK_ROOT" >&2; exit 2; }
command -v docker >/dev/null || { echo "docker is required for GDB" >&2; exit 2; }
tc275_session
cp -- "$elf" "$tc275_tmp/ulmk"
"$ULMK_HIL_FLASH" "$tc275_tmp/ulmk"
tc275_server "$ULMK_HIL_OCD_CFG"

dump() {
	local budget=$1
	shift
	docker run --rm --network host -v "$tc275_tmp:/elf:ro" "$ULMK_HIL_GDB_IMAGE" \
		timeout "$budget" tricore-elf-gdb -batch /elf/ulmk \
		-ex "set remotetimeout $budget" \
		-ex "target extended-remote :$ULMK_HIL_GDB_PORT" "$@" \
		-ex 'x/wx &g_ulmk_board_hil_scratch' \
		-ex 'x/wx &g_ulmk_console_log_len' \
		-ex 'x/2048cb &g_ulmk_console_log' \
		-ex 'bt 4'
}

log="$tc275_tmp/gdb.log"
rc=0
dump 45 -ex 'monitor reset halt' -ex 'break ulmk_kern_trap_panic' \
	-ex "break ${ULMK_HIL_BREAK_DONE:?}" -ex continue >"$log" 2>&1 || rc=$?
if (( rc == 124 )); then
	# No breakpoint hit. Never mix a partial dump with the retry.
	kill -0 "$tc275_pid"
	rc=0
	dump 20 -ex 'monitor halt' >"$log" 2>&1 || rc=$?
fi
tail -80 "$log"
(( rc == 0 )) || exit "$rc"
kill -0 "$tc275_pid"
decoded=$(python3 "$decoder" "$log")
printf '%s\n' "$decoded"
if [[ -n $fail && $decoded == *"$fail"* ]] ||
   grep -Eq 'Breakpoint [0-9]+, .*ulmk_kern_trap_panic' "$log"; then
	echo "FAIL: failure marker or trap in RAM-log session" >&2
	exit 1
fi
[[ $decoded == *"$expect"* ]] || { echo "FAIL: missing $expect" >&2; exit 1; }
echo "PASS: $expect"
