#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
source "$(dirname "$0")/hil-config.sh"
source "$SCRIPTS/session.sh"
tc275_preflight
tc275_uart_idle "$ULMK_HIL_SERIAL"

exec python3 - "${1:?elf}" "${2:?regex}" "${3:-30}" <<'PY'
import math
import os
import re
import signal
import subprocess
import sys
import time

import serial

_, elf, pattern, seconds = sys.argv
timeout = float(seconds)
if not math.isfinite(timeout) or timeout <= 0:
    sys.exit("invalid UART timeout")
rx = re.compile(pattern.encode())
env = os.environ
baud = int(env["ULMK_HIL_SERIAL_BAUD"])
subprocess.run([env["ULMK_HIL_FLASH"], elf], pass_fds=(9,), check=True)

# Hot-attach after opening UART, so the console reader drains even during
# release. No reset halt: that races the OCDS sequencer on this kit.
cmd = [env["ULMK_HIL_OCD"], "-s", env["ULMK_HIL_OCD_SCRIPTS"],
       "-s", env["ULMK_HIL_OCD_BOARD_DIR"], "-f", env["ULMK_HIL_OCD_CFG"],
       "-c", "gdb port disabled; reset_config none separate; init; "
             "targets tc27x.cpu0; ulmk_release_run; resume; after 200; shutdown"]
buf = bytearray()
with serial.Serial(env["ULMK_HIL_SERIAL"], baud, timeout=0.2, exclusive=True) as uart:
    deadline = time.monotonic() + timeout
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    signal.signal(signal.SIGHUP, lambda *_: sys.exit(129))
    with subprocess.Popen(cmd) as ocd:
        try:
            while time.monotonic() < deadline:
                if ocd.poll() not in (None, 0):
                    sys.exit(f"UART release failed: OpenOCD exit {ocd.returncode}")
                buf.extend(uart.read(4096))
                if buf and rx.search(buf):
                    time.sleep(0.5)
                    buf.extend(uart.read(8192))
                    break
            if ocd.wait(timeout=5):
                sys.exit(f"UART release failed: OpenOCD exit {ocd.returncode}")
        finally:
            if ocd.poll() is None:
                ocd.kill()

if not buf:
    sys.exit("FAIL: UART captured 0 bytes after flash + start")
sys.stdout.buffer.write(b"===== uart =====\n" + buf + b"\n")
if not rx.search(buf):
    sys.exit(f"FAIL: pattern /{pattern}/ not found in UART capture")
print(f"PASS: UART matched /{pattern}/")
PY
