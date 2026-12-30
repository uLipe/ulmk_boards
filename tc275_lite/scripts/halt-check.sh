#!/usr/bin/env bash
# Smoke-check: after flash, CPU halts inside _start.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

# shellcheck source=/dev/null
source "$(dirname "$0")/aurix-env.sh"
source_aurix_env || {
	echo "env.sh not found" >&2
	exit 1
}

OCD="${ULMK_AURIX_PREFIX}/bin/openocd"
OCD_SEARCH=(-s "${ULMK_AURIX_PREFIX}/share/openocd/scripts" -s "${ROOT}/openocd")
source "$ROOT/scripts/session.sh"
tc275_preflight
out="$(timeout --kill-after=5 20 "$OCD" "${OCD_SEARCH[@]}" \
	-f "$ROOT/openocd/tc275_lite_hil.cfg" \
	-c 'gdb port disabled; init; reset halt; reg PC; shutdown' 2>&1)" ||
	{ echo "$out" >&2; exit 1; }
pc="$(awk 'tolower($1) == "pc" && $2 == "(/32):" {print $3; exit}' <<<"$out")"

if [[ -z "$pc" ]]; then
	echo "no PC line in OpenOCD response: $out" >&2
	exit 1
fi

pc_val=$((pc))
start=0xA0000010
end=0xA00000D4

if (( pc_val >= start && pc_val <= end )); then
	echo "OK: PC=${pc} (inside _start @ 0xA0000030)"
	exit 0
fi

echo "FAIL: PC=${pc} not in _start [0xA0000010, 0xA00000D4]" >&2
exit 1
