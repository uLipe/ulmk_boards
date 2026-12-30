#!/usr/bin/env bash
# hil-rtt-capture.sh — flash + dump SEGGER RTT up-buffer; match regex.
#
# Uses JLinkExe savebin (reliable).  JLinkRTTLogger often misses the CB when
# it resets the target before SEGGER_RTT_Init().
#
# Usage: hil-rtt-capture.sh <elf> <regex> [settle_secs]
set -euo pipefail

SCRIPTS="$(cd "$(dirname "$0")" && pwd)"
ELF="${1:-}"
PATTERN="${2:-.}"
SETTLE_S="${3:-2}"

if [[ -z "$ELF" || ! -f "$ELF" ]]; then
	echo "usage: $0 <elf> <regex> [settle_secs]" >&2
	exit 1
fi

# shellcheck source=/dev/null
source "${SCRIPTS}/hil-config.sh"

linum_lock
if [[ ! $SETTLE_S =~ ^(0|[1-9][0-9]{0,3})$ || ! ${ULMK_HIL_SKIP_FLASH:-0} =~ ^[01]$ ]]; then
	echo "invalid RTT settle time or ULMK_HIL_SKIP_FLASH" >&2
	exit 2
fi
command -v "${ULMK_JLINK:-JLinkExe}" >/dev/null ||
	{ echo "missing J-Link Commander" >&2; exit 2; }
grep -aE -- "$PATTERN" </dev/null || [[ $? == 1 ]] || exit 2
NM="${ULMK_NM:-arm-none-eabi-nm}"
RTT_ADDR="$("$NM" "$ELF" | awk '$NF == "_SEGGER_RTT" {print $1}')"
if [[ ! $RTT_ADDR =~ ^[0-9a-fA-F]{8}$ ]] ||
   (( 16#$RTT_ADDR < 0x24000000 || 16#$RTT_ADDR > 0x2407ffc0 || 16#$RTT_ADDR % 4 )); then
	echo "invalid or missing _SEGGER_RTT in ELF: $RTT_ADDR" >&2
	exit 2
fi

tmp="$(mktemp -d "${TMPDIR:-/tmp}/linum-rtt.XXXXXXXX")"
trap 'rm -rf -- "$tmp"' EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
LOG="$tmp/console.log"

if [[ "${ULMK_HIL_SKIP_FLASH:-0}" != "1" ]]; then
	ULMK_PROBE=jlink "${SCRIPTS}/flash.sh" "$ELF"
fi

python3 "$SCRIPTS/rtt.py" "$RTT_ADDR" "$SETTLE_S" "$tmp" >"$LOG"

echo "===== RTT capture ====="
cat "$LOG"
echo
echo "======================="

if grep -aE -- "$PATTERN" "$LOG" >/dev/null; then
	echo "PASS: matched /$PATTERN/"
	exit 0
elif [[ $? != 1 ]]; then
	exit 2
fi
echo "FAIL: no match for /$PATTERN/" >&2
exit 1
