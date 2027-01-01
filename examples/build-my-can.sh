#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

boards=${BOARDS:-$(cd "$(dirname "$0")/.." && pwd)}
kernel=${ULMK:-"$boards/../ulmk"}
app=${1:-"$boards/examples/my_can"}
export PATH="/opt/tricore-gcc-bin:/opt/arm-gcc-bin:$PATH"

# Only this application is visible to the kernel's sibling component scan.
work=$(mktemp -d /tmp/my-can.XXXXXXXX)
mkdir "$work/ulmk" "$work/ulmk_apps"
ln -s "$kernel"/* "$work/ulmk/"
ln -s "$(realpath "$app")" "$work/ulmk_apps/my_can"
ln -s "$kernel/../ulmk_userspace_drivers" "$work/ulmk_userspace_drivers"

build() {
	local kit=$1 arch=$2 rx=$3
	local build="$work/$kit"
	local registry="$build/external/ulmk_userspace_drivers/devices.inc"

	cmake -S "$work/ulmk" -B "$build" -GNinja \
		-DCMAKE_TOOLCHAIN_FILE="$work/ulmk/cmake/toolchain-$arch-gcc.cmake" \
		-DULMK_CHIP_DIR="$boards/$kit" \
		-DULMK_EXTERNAL_COMPONENTS=ulmk_userspace_drivers \
		-DULMK_COMP_ulmk_userspace_drivers_ENABLED=ON \
		-DULMK_COMP_my_can_ENABLED=ON
	cmake --build "$build" --target ulmk --parallel 4 -- --quiet
	if ! grep -Fq '"/dev/can0"' "$registry" ||
	   ! grep -Fq "\"/dev/$rx\"" "$registry" ||
	   ! grep -aFq "my_can: /dev/can0 -> /dev/$rx" "$build/ulmk"; then
		printf '%s: check CAN paths in registry and ELF\n' "$kit" >&2
		exit 1
	fi
	if [[ -n ${OUT:-} ]]; then
		cp "$build/ulmk" "$OUT/$kit.elf"
	fi
	printf '%s: my_can linked (can0 -> %s)\n' "$kit" "$rx"
}

build tc275_lite tricore can0
build witte_linum arm can1
