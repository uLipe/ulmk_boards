#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
source "$(dirname "$0")/hil-config.sh"
linum_lock
port=$ULMK_HIL_SERIAL
if [[ ! -c $port || ! -r $port || ! -w $port ]] || fuser -s "$port"; then
	echo "UART busy or unavailable: $port" >&2
	exit 2
elif [[ $? != 1 ]]; then
	echo "cannot check UART: $port" >&2
	exit 2
fi

exec python3 - "${1:?elf}" "${2:?regex}" "${3:-30}" <<'PY'
import math
import os
import re
import subprocess
import sys
import time

import serial

_, elf, pattern, seconds = sys.argv
timeout = float(seconds)
if not math.isfinite(timeout) or timeout <= 0:
    sys.exit("invalid UART timeout")
rx = re.compile(pattern.encode())
baud = int(os.environ["ULMK_HIL_SERIAL_BAUD"])
subprocess.run([os.environ["ULMK_HIL_FLASH"], elf], pass_fds=(9,), check=True)
buf = bytearray()
with serial.Serial(os.environ["ULMK_HIL_SERIAL"], baud, timeout=0.2, exclusive=True) as uart:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        buf.extend(uart.read(4096))
        if buf and rx.search(buf):
            time.sleep(0.5)
            buf.extend(uart.read(8192))
            break
if not buf:
    sys.exit("FAIL: UART captured 0 bytes after flash + start")
sys.stdout.buffer.write(b"===== uart =====\n" + buf + b"\n")
if not rx.search(buf):
    sys.exit(f"FAIL: pattern /{pattern}/ not found in UART capture")
print(f"PASS: UART matched /{pattern}/")
PY
