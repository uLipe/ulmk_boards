#!/usr/bin/env bash
# tc275_lite/scripts/start-tas.sh — start Infineon TAS server (before openocd).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=/dev/null
source "${SCRIPT_DIR}/aurix-env.sh"
source "${SCRIPT_DIR}/session.sh"

TAS_PORT="${ULMK_TAS_PORT:-24817}"
WAIT_SECS="${ULMK_TAS_WAIT_SECS:-15}"
VERBOSE=1

usage() {
	cat <<EOF
usage: $(basename "$0") [options]

Start Infineon tas_server for AURIX flash/debug.

Options:
  -v, --verbose   Show pid and port check (default)
  -q, --quiet     Only print errors
  -h, --help      This help
EOF
}

log() {
	if [[ "$VERBOSE" -eq 1 ]]; then echo "$@"; fi
}

warn() {
	echo "warning: $*" >&2
}

wait_for_tas() {
	local pid="$1"
	local i max

	max=$((WAIT_SECS * 2))
	for ((i = 0; i < max; i++)); do
		if ! kill -0 "$pid" 2>/dev/null; then
			wait "$pid" 2>/dev/null || true
			echo "error: tas_server exited during startup" >&2
			echo "       check libftd2xx (glibc), USB cable, and udev rules" >&2
			return 1
		fi
		if tas_listening; then
			log "tas_server alive — pid ${pid}, listening on tcp/${TAS_PORT}"
			log "leave this terminal open; Ctrl+C to stop"
			return 0
		fi
		sleep 0.5
	done

	warn "tas_server did not listen on tcp/${TAS_PORT}"
	return 1
}

while [[ $# -gt 0 ]]; do
	case "$1" in
	-v|--verbose) VERBOSE=1; shift ;;
	-q|--quiet)   VERBOSE=0; shift ;;
	-h|--help)    usage; exit 0 ;;
	*)            echo "unknown option: $1" >&2; usage >&2; exit 1 ;;
	esac
done

if [[ ! $WAIT_SECS =~ ^[1-9][0-9]{0,3}$ || ! $TAS_PORT =~ ^[1-9][0-9]{0,4}$ ]] ||
   (( TAS_PORT > 65535 )); then
	echo "invalid ULMK_TAS_PORT or ULMK_TAS_WAIT_SECS" >&2
	exit 2
fi

if tas_listening; then
	log "external listener on tcp/${TAS_PORT}; not starting another TAS server"
	exit 0
fi

exec 8<"$SCRIPT_DIR"
flock -n 8 || { echo "TAS startup already in progress" >&2; exit 1; }

if ! source_aurix_env; then
	echo "env.sh not found — run: ${SCRIPT_DIR}/install-host-tools.sh --help" >&2
	exit 1
fi

if [[ -z "${ULMK_TAS_SERVER:-}" || ! -x "${ULMK_TAS_SERVER}" ]]; then
	echo "tas_server not configured in env.sh" >&2
	echo "re-run installer with: --tas-archive /path/to/DAS_*_linux_x64.deb" >&2
	exit 1
fi

if [[ "$(id -u)" -eq 0 && -n "${SUDO_USER:-}" && "${SUDO_USER}" != root ]]; then
	warn "running as root — prefer: ${SCRIPT_DIR}/start-tas.sh (udev rules)"
fi

tc275_pid=
trap tc275_stop_child EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
log "starting: ${ULMK_TAS_SERVER}"
"${ULMK_TAS_SERVER}" &
tc275_pid=$!
wait_for_tas "$tc275_pid"
wait "$tc275_pid"
