#!/usr/bin/env bash
# witte_linum host session settings.
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SCRIPTS="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

linum_lock() {
	# Preserve the capture's lock across flash and both RTT transfers.
	if [[ ! /proc/self/fd/9 -ef "$ROOT" ]]; then
		exec 9<"$ROOT"
	fi
	flock -n 9 || { echo "Linum session busy" >&2; return 2; }
}

export ULMK_HIL_FLASH="${SCRIPTS}/flash.sh"
export ULMK_HIL_SERIAL="${ULMK_HIL_SERIAL:-/dev/ttyACM0}"
export ULMK_HIL_SERIAL_BAUD="${ULMK_HIL_SERIAL_BAUD:-921600}"
export ULMK_PROBE="${ULMK_PROBE:-jlink}"
