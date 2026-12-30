#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Sourced by TC275 host scripts. The TAS server has its own lifetime.

tc275_lock() {
	local board
	board="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
	# Regression -> capture -> flash inherit the same open file description.
	if [[ ! /proc/self/fd/9 -ef "$board" ]]; then
		exec 9<"$board"
	fi
	flock -n 9 || { echo "TC275 session busy" >&2; return 2; }
}

tas_listening() {
	# Do not connect a dummy client to TAS or require a host-visible PID.
	local port="${ULMK_TAS_PORT:-24817}"
	[[ $port =~ ^[0-9]{1,5}$ ]] && (( 10#$port > 0 && 10#$port <= 65535 )) || return 1
	awk -v port="$(printf ':%04X' "$((10#$port))")" \
		'$4 == "0A" && $2 ~ port "$" { found=1 } END { exit !found }' \
		/proc/net/tcp*
}

tc275_preflight() {
	tc275_lock || return 2
	if pgrep -x openocd >/dev/null; then
		echo "OpenOCD already running; close it before using TAS" >&2
		return 2
	elif [[ $? != 1 ]]; then
		echo "cannot check OpenOCD" >&2
		return 2
	fi
	if [[ ${ULMK_HIL_REQUIRE_TAS:-1} != 0 ]] && ! tas_listening; then
		echo "TAS not listening on TCP ${ULMK_TAS_PORT:-24817}" >&2
		return 2
	fi
}

tc275_uart_idle() {
	local port=$1
	if [[ ! -c $port || ! -r $port || ! -w $port ]]; then
		echo "UART missing or inaccessible: $port" >&2
		return 2
	fi
	if fuser -s "$port"; then
		echo "UART in use: $port" >&2
		return 2
	elif [[ $? != 1 ]]; then
		echo "cannot check UART: $port" >&2
		return 2
	fi
}

tc275_owns_job() {
	# A grouped subshell would lose the parent shell's job table.
	jobs -pr | grep -Fxq "$1" || jobs -ps | grep -Fxq "$1"
}

tc275_stop_child() {
	local pid="${tc275_pid:-}" i
	[[ -n $pid ]] || return 0
	tc275_pid=
	# The shell may already have reaped the process. Never signal a stale PID.
	if tc275_owns_job "$pid"; then
		kill -TERM "$pid" 2>/dev/null || :
		for ((i=0; i<60; i++)); do
			kill -0 "$pid" 2>/dev/null || break
			sleep 0.1
		done
		if tc275_owns_job "$pid"; then
			kill -KILL "$pid" 2>/dev/null || :
		fi
	fi
	wait "$pid" 2>/dev/null || :
}

tc275_cleanup() {
	trap '' HUP INT TERM
	tc275_stop_child
	rm -rf -- "$tc275_tmp"
}

tc275_session() {
	tc275_preflight
	tc275_pid=
	tc275_tmp=$(mktemp -d "${TMPDIR:-/tmp}/tc275.XXXXXXXX")
	trap tc275_cleanup EXIT
	trap 'exit 129' HUP
	trap 'exit 130' INT
	trap 'exit 143' TERM
}

tc275_server() {
	local cfg="$1" port="${ULMK_OCD_GDB_PORT:-3333}" i
	shift
	[[ $port =~ ^[1-9][0-9]{0,4}$ ]] && ((port <= 65535)) || return 2
	"${ULMK_AURIX_PREFIX}/bin/openocd" \
		-s "${ULMK_AURIX_PREFIX}/share/openocd/scripts" \
		-s "$ROOT/openocd" -f "$cfg" -c "gdb port $port" "$@" \
		>"$tc275_tmp/openocd.log" 2>&1 &
	tc275_pid=$!
	# A reachable TCP port alone could belong to a different debugger.
	for ((i=0; i<100; i++)); do
		kill -0 "$tc275_pid" 2>/dev/null || break
		if grep -Fq "Listening on port $port for gdb connections" \
			"$tc275_tmp/openocd.log"; then
			return 0
		fi
		sleep 0.1
	done
	cat "$tc275_tmp/openocd.log" >&2
	echo "OpenOCD did not start GDB on :$port" >&2
	return 1
}

tc275_diagnostic() {
	ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
	source "$ROOT/scripts/aurix-env.sh"
	source_aurix_env || { echo "env.sh not found" >&2; return 1; }
	tc275_session
	tc275_server "$ROOT/openocd/tc275_lite_hil.cfg" "$@"
}
