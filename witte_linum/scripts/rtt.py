#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Capture channel 0 of Linum's 32-bit SEGGER RTT console."""

import os
from pathlib import Path
import struct
import subprocess
import sys
from typing import NamedTuple


class UpBuffer(NamedTuple):
	address: int
	size: int
	write: int
	read: int


def descriptor(cb: bytes) -> UpBuffer:
	if len(cb) != 64 or not cb.startswith(b"SEGGER RTT\0"):
		raise ValueError("invalid RTT control block")
	channels, = struct.unpack_from("<I", cb, 0x10)
	up = UpBuffer(*struct.unpack_from("<IIII", cb, 0x1c))
	# SEGGER_RTT_Conf.h: two up channels, channel zero in AXI SRAM.
	if not 1 <= channels <= 2 or not 2 <= up.size <= 4096:
		raise ValueError("invalid RTT channel count or size")
	if not 0x24000000 <= up.address <= 0x24080000 - up.size:
		raise ValueError("RTT buffer outside AXI SRAM")
	if max(up.write, up.read) >= up.size:
		raise ValueError("invalid RTT offsets")
	return up


def decode(up: UpBuffer, raw: bytes) -> bytes:
	if len(raw) != up.size:
		raise ValueError("wrong RTT payload size")
	if up.read == up.write:
		raise ValueError("RTT up-buffer empty")
	if up.read < up.write:
		return raw[up.read:up.write]
	return raw[up.read:] + raw[:up.write]


def jlink(tmp: Path, commands: str, settle: int = 0) -> None:
	script = tmp / "capture.jlink"
	script.write_text(f"si SWD\nspeed 4000\nconnect\n{commands}\ng\nq\n")
	cmd = [os.environ.get("ULMK_JLINK", "JLinkExe"), "-device", "STM32H753ZI",
	       "-if", "SWD", "-speed", "4000", "-autoconnect", "1",
	       "-ExitOnError", "1", "-CommanderScript", str(script)]
	subprocess.run(cmd, stdout=sys.stderr, check=True, timeout=20 + settle)


def capture(address: str, settle: int, tmp: Path) -> bytes:
	cb = tmp / "descriptor.bin"
	snapshot = tmp / "snapshot.bin"
	payload = tmp / "payload.bin"
	jlink(tmp, f'r\ng\nsleep {settle * 1000}\nhalt\nsavebin "{cb}" 0x{address} 0x40',
	      settle)
	up = descriptor(cb.read_bytes())
	# Target runs between sessions. Sample both offsets again while halted
	# with the payload; never infer wrap from stale bytes in the ring.
	jlink(tmp, f'halt\nsavebin "{snapshot}" 0x{address} 0x40\n'
	      f'savebin "{payload}" 0x{up.address:08x} 0x{up.size:x}')
	current = descriptor(snapshot.read_bytes())
	if current.address != up.address or current.size != up.size:
		raise ValueError("RTT descriptor changed between transfers")
	return decode(current, payload.read_bytes())


if __name__ == "__main__":
	try:
		sys.stdout.buffer.write(capture(sys.argv[1], int(sys.argv[2]), Path(sys.argv[3])))
	except (ValueError, OSError, subprocess.SubprocessError) as exc:
		sys.exit(f"RTT capture failed: {exc}")
