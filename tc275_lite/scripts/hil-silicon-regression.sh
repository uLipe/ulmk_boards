#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

usage() {
	cat <<'EOF'
From tc275_lite/ (sibling ulmk, ulmk_apps and ulmk_boards checkouts):
  scripts/hil-silicon-regression.sh --list
  ULMK_HIL_SERIAL=/dev/ttyUSB1 scripts/hil-silicon-regression.sh

--list audits all gates without building or accessing hardware.
Without arguments, rebuild and flash every gate, UP then SMP. Start TAS
separately and leave OpenOCD and the UART idle. Set ULMK_HIL_SERIAL to
the kit UART unless exactly one IFX DAS AURIX Lite Kit VCOM is present.
Exit: 0 success, 1 failed gates, 2 invalid inventory or unavailable setup.
EOF
}

die() {
	echo "ERROR: $*" >&2
	exit 2
}

if (( $# )); then
	[[ $# == 1 ]] || die "expected --list, --help or no arguments"
	case "$1" in
		--help|-h) usage; exit 0 ;;
		--list) ;;
		*) die "unknown option: $1" ;;
	esac
fi

scripts=$(cd "$(dirname "$0")" && pwd -P)
board=${scripts%/scripts}
workspace=$(cd "$board/../.." && pwd -P)
export ULMK_ROOT="$workspace/ulmk"
silicon="$workspace/ulmk_apps/silicon"
build="$workspace/build/ulipe-tricore-tc275_lite"

# Preserve the mandatory inventory and order even if an apps checkout
# is incomplete. New components join both modes unless named silicon_smp_*.
cases=(
	silicon_mem_grant silicon_smp_ipc silicon_smp_smoke silicon_stress
	silicon_cap_neg silicon_device_manager silicon_wcet silicon_irq_stress
	silicon_baseline silicon_fault_policy silicon_e2e silicon_unit
	silicon_ipc_pi silicon_destroy_waiters silicon_kill_rendezvous
	silicon_pool_exhaust silicon_recv_or_notif_race
)
[[ -f "$silicon/CMakeLists.txt" ]] || die "missing silicon package: $silicon"
for dir in "$silicon"/*/; do
	name=$(basename "$dir")
	[[ $name == silicon_* || -f "${dir}CMakeLists.txt" ]] || continue
	[[ $name =~ ^silicon_[a-z0-9_]+$ ]] || die "unclassified component: $dir"
	if [[ " ${cases[*]} " != *" $name "* ]]; then
		cases+=("$name")
	fi
done

gates=()
for name in "${cases[@]}"; do
	grep -Eq "^[[:space:]]*NAME[[:space:]]+$name[[:space:]]*$" \
		"$silicon/$name/CMakeLists.txt" || die "missing or mismatched component: $name"
	if [[ $name != silicon_smp_* ]]; then
		gates+=("UP $name")
	fi
done
up=${#gates[@]}
for name in "${cases[@]}"; do
	gates+=("SMP $name")
done
echo "TC275 silicon: $up UP + ${#cases[@]} SMP = ${#gates[@]} gates" >&2
if [[ ${1:-} == --list ]]; then
	printf '%s\n' "${gates[@]}"
	exit 0
fi

check_idle() {
	local port=$ULMK_HIL_SERIAL

	[[ -c $port && -r $port && -w $port ]] || die "UART missing or inaccessible: $port"
	if pgrep -x openocd; then
		die "OpenOCD already running"
	else
		[[ $? == 1 ]] || die "cannot check OpenOCD"
	fi
	if fuser "$port"; then
		die "UART in use: $port"
	else
		[[ $? == 1 ]] || die "cannot check UART: $port"
	fi
}

capture() (
	# hil_serial_expect.sh and flash.sh normally kill unrelated sessions.
	# Disable their cleanup commands in this Bash subprocess tree only.
	pkill() { return 0; }
	fuser() { return 0; }
	export -f pkill fuser
	bash "$scripts/hil-serial-capture.sh" "$build/ulmk" "${1^^}: PASS" 20
)

build_gate() {
	local mode=$1 name=$2 smp=0 wcet=0
	local opts=()
	local cache=$build/CMakeCache.txt

	if [[ $mode == SMP ]]; then
		opts+=(--enable-smp)
		smp=1
	fi
	if [[ $name == silicon_wcet ]]; then
		wcet=1
	fi
	python3 tools/dev.py build --board "$board" --clean "${opts[@]}" \
		--no-components --component "$name" || return 1
	if [[ ! -s "$build/ulmk" ]] ||
	   ! grep -Eq "^ULMK_CONFIG_ENABLE_SMP:[^=]+=$smp$" "$cache" ||
	   ! grep -Eq "^ULMK_CONFIG_SYSCALL_WCET:[^=]+=$wcet$" "$cache" ||
	   ! grep -Eq "^ULMK_COMP_${name}_ENABLED:[^=]+=ON$" "$cache"; then
		echo "Missing ELF or wrong component/SMP/WCET in $build" >&2
		return 1
	fi
}

if [[ -z ${ULMK_HIL_SERIAL:-} ]]; then
	shopt -s nullglob
	ports=(/dev/serial/by-id/usb-IFX_DAS_JDS_AURIX_LITE_KIT_*-if01-port0)
	[[ ${#ports[@]} == 1 ]] || die "found ${#ports[@]} kit UARTs; set ULMK_HIL_SERIAL"
	ULMK_HIL_SERIAL=${ports[0]}
fi
[[ $ULMK_HIL_SERIAL == /* ]] || die "ULMK_HIL_SERIAL must be an absolute path"
export ULMK_HIL_SERIAL
echo "UART: $ULMK_HIL_SERIAL"
cd "$ULMK_ROOT" || die "missing sibling ulmk checkout"
[[ -f tools/dev.py ]] || die "missing $ULMK_ROOT/tools/dev.py"
exec 9<"$board"
flock -n 9 || die "cannot lock TC275 regression"
check_idle

failed=()
for gate in "${gates[@]}"; do
	read -r mode name <<<"$gate"
	echo "=== $gate ==="
	if ! build_gate "$mode" "$name"; then
		failed+=("$gate: build")
		echo "FAIL $gate: build" >&2
		continue
	fi
	check_idle
	if capture "$name"; then
		echo "PASS $gate"
	else
		failed+=("$gate: flash/UART")
		echo "FAIL $gate: flash/UART" >&2
	fi
done

if (( ${#failed[@]} )); then
	echo "FAILED ${#failed[@]}/${#gates[@]} gates:" >&2
	printf '  %s\n' "${failed[@]}" >&2
	exit 1
fi
echo "PASS ${#gates[@]}/${#gates[@]} TC275 silicon gates"
