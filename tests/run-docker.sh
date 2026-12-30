#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

boards=$(cd "$(dirname "$0")/.." && pwd)
drivers=${ULMK_USERSPACE_DRIVERS:-"$boards/../ulmk_userspace_drivers"}

if (($# == 0)); then
	set -- board_start hil_sessions ipc_codecs linum_native linum_transfers \
		portable tc275_transfers ../tc275_lite/tests/driver_unit \
		../tc275_lite/drivers/gpsr/tests
fi

exec docker run --rm --network none --tmpfs /tmp:exec \
	--mount "type=bind,src=$boards,dst=/ulmk_boards,readonly" \
	--mount "type=bind,src=$boards/../ulmk,dst=/workspace,readonly" \
	--mount "type=bind,src=$drivers,dst=/ulmk_userspace_drivers,readonly" \
	-w /ulmk_boards/tests ulipe-microkernel:dev sh -ec '
		for suite do
			timeout -k 10s 120s make -C "$suite" ULMK=/workspace \
				BUILD="/tmp/${suite##*/}" gen_config run
		done
	' sh "$@"
