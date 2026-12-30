#!/usr/bin/env bash
# tc275_lite/scripts/debug.sh — start OpenOCD GDB server (port 3333).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# shellcheck source=/dev/null
source "$(dirname "$0")/aurix-env.sh"
if ! source_aurix_env; then
	echo "env.sh not found — run: scripts/install-host-tools.sh" >&2
	exit 1
fi

OPENOCD="${ULMK_AURIX_PREFIX}/bin/openocd"
OCD_SCRIPTS="${ULMK_AURIX_PREFIX}/share/openocd/scripts"
BOARD_OCD="${ROOT}/openocd"
OCD_CFG="${ULMK_OCD_CFG:-${BOARD_OCD}/tc275_lite_hil.cfg}"

if [[ ! -x "$OPENOCD" ]]; then
	echo "openocd not found at ${OPENOCD}" >&2
	exit 1
fi

source "$ROOT/scripts/session.sh"
tc275_session

release_on_exit() {
	local rc=$?
	tc275_cleanup
	# Only the CPU0 profile defines ulmk_release_run, even for SMP debug.
	# A post-mortem hot attach must leave the original state untouched.
	if [[ $OCD_CFG -ef $BOARD_OCD/tc275_lite_hotattach.cfg ]]; then
		return
	fi
	if ! timeout --kill-after=5 20 "$OPENOCD" -s "$OCD_SCRIPTS" -s "$BOARD_OCD" \
		-f "$BOARD_OCD/tc275_lite_hil.cfg" \
		-c "gdb port disabled; reset_config none separate; init; targets tc27x.cpu0; halt; ulmk_release_run; resume; after 300; shutdown"; then
		echo "debug: failed to release target" >&2
		exit 1
	fi
	echo "debug: released target (ulmk_release_run)"
	exit "$rc"
}

echo "openocd: ${OPENOCD}"
echo "config:  ${OCD_CFG}"
tc275_server "$OCD_CFG"
trap release_on_exit EXIT
echo "GDB: tricore-elf-gdb -ex 'target remote :${ULMK_OCD_GDB_PORT:-3333}' <elf>"
echo "OpenOCD log: $tc275_tmp/openocd.log"
wait "$tc275_pid" || { rc=$?; cat "$tc275_tmp/openocd.log" >&2; exit "$rc"; }
