#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Offline BSP host-script tests. No USB passthrough or Docker socket."""

import fcntl
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import unittest


BOARDS = Path(__file__).resolve().parents[2]
TC = "tc275_lite"
LINUM = "witte_linum"

OPENOCD = r"""
import os, signal, sys, time
from pathlib import Path
signal.alarm(12)
args = sys.argv[1:]
cmd = args[args.index("-c") + 1]
cfg = Path(args[args.index("-f") + 1]).name
with open(os.environ["EVENTS"], "a") as f:
    print(cfg, cmd, file=f)
if os.getenv("FAIL") and os.environ["FAIL"] in cmd:
    sys.exit(7)
if cmd.startswith("gdb port ") and "disabled" not in cmd:
    print(f"Listening on port {cmd.split()[-1]} for gdb connections", flush=True)
    Path("child").write_text(str(os.getpid()))
    if os.getenv("DETACH"):
        time.sleep(.4)
        sys.exit(0)
    signal.pause()
if os.getenv("BLOCK") and os.environ["BLOCK"] in cmd:
    Path("child").write_text(str(os.getpid()))
    signal.pause()
"""

JLINK = r"""
import os, shlex, struct, sys
from pathlib import Path
assert sys.argv[sys.argv.index("-ExitOnError") + 1] == "1"
file = Path(sys.argv[sys.argv.index("-CommanderScript") + 1])
with open(os.environ["EVENTS"], "a") as log:
    print(file, file=log)
    if file.name == os.getenv("FAIL"):
        sys.exit(9)
    for line in file.read_text().splitlines():
        if not line.startswith("savebin "):
            continue
        _, dst, addr, count = shlex.split(line)
        dst = Path(dst)
        assert dst.parent == file.parent
        print(dst.name, file=log)
        if os.getenv("FAIL") == dst.name:
            sys.exit(9)
        if os.getenv("MISS") == dst.name:
            continue
        if dst.name == "payload.bin":
            assert int(count, 0) == 16 and int(addr, 0) == 0x24001000
            data = bytes.fromhex(os.environ["PAYLOAD"])
        else:
            assert int(count, 0) == 64 and int(addr, 0) == 0x24000000
            data = bytes.fromhex(os.environ["CB"])
            if dst.name == "snapshot.bin" and os.getenv("SNAP"):
                data = bytes.fromhex(os.environ["SNAP"])
        dst.write_bytes(data)
"""

SERIAL = r"""
import os, time
class Serial:
    def __init__(self, port, baud, timeout, exclusive):
        assert exclusive
        with open(os.environ["EVENTS"], "a") as log:
            print("OPEN UART", file=log)
    def __enter__(self):
        return self
    def __exit__(self, *args):
        pass
    def read(self, size):
        time.sleep(.01)
        return os.getenv("UART", "").encode()
"""


def control_block(address=0x24001000, size=16, wr=4, rd=0, channels=2):
	cb = bytearray(64)
	cb[:10] = b"SEGGER RTT"
	struct.pack_into("<I", cb, 16, channels)
	struct.pack_into("<IIII", cb, 28, address, size, wr, rd)
	return cb.hex()


class Sessions(unittest.TestCase):
	def setUp(self):
		tmp = tempfile.TemporaryDirectory()
		self.addCleanup(tmp.cleanup)
		self.base = Path(tmp.name)
		self.tools = self.base / "bin"
		self.tools.mkdir()
		self.tmp = self.base / "private tmp"
		self.tmp.mkdir()
		self.events = self.base / "events"
		self.events.touch()
		for board in (TC, LINUM):
			shutil.copytree(BOARDS / board / "scripts", self.base / board / "scripts")
		(self.base / TC / "openocd").mkdir()
		for profile in ("hil", "hil_smp", "hotattach"):
			(self.base / TC / "openocd" / f"tc275_lite_{profile}.cfg").touch()
		(self.base / "env.sh").write_text('export ULMK_TAS_SERVER="$ULMK_AURIX_PREFIX/bin/tas_server"\n')
		vendor = self.base / "share/openocd/scripts/interface"
		vendor.mkdir(parents=True)
		(vendor / "tas_client.cfg").touch()
		hil = self.base / "tools/hil"
		hil.mkdir(parents=True)
		(hil / "decode_gdb_console.py").write_text("import sys\nprint(open(sys.argv[1]).read())")
		elf = bytearray(88)
		elf[:4] = b"\x7fELF"
		struct.pack_into("<I", elf, 28, 52)
		struct.pack_into("<HH", elf, 42, 32, 1)
		struct.pack_into("<IIIIII", elf, 52, 1, 84, 0, 0xa0000000, 4, 4)
		(self.base / "app").write_bytes(elf)
		self.mock("openocd", OPENOCD, "python3")
		self.mock("probe", JLINK, "python3")
		self.mock("JLinkExe", "exit 99")
		self.mock("fuser", '[[ "$1" == -s ]] || exit 3\nexit "${BUSY:-1}"')
		self.mock("docker", 'echo "${GDB:-SILICON_UNIT: PASS}"\nexit "${GDB_RC:-0}"')
		self.mock("nm", 'echo "${SYMBOL:-24000000 B _SEGGER_RTT}"')
		self.mock("objcopy", 'cp "$3" "$4"')
		self.mock("tas_server", 'echo "TAS" >>"$EVENTS"; exit 4')
		(self.tools / "serial.py").write_text(SERIAL)
		self.tas = socket.socket()
		self.addCleanup(self.tas.close)
		self.tas.bind(("127.0.0.1", 0))
		self.tas.listen()
		self.env = dict(PATH=f"{self.tools}:/usr/bin:/bin", PYTHONPATH=str(self.tools),
		                HOME=str(self.base), TMPDIR=str(self.tmp), EVENTS=str(self.events),
		                ULMK_AURIX_PREFIX=str(self.base), ULMK_ROOT=str(self.base),
		                ULMK_TAS_PORT=str(self.tas.getsockname()[1]), ULMK_HIL_SERIAL="/dev/null",
		                ULMK_JLINK="probe", ULMK_NM="nm", ULMK_OBJCOPY="objcopy",
		                CB=control_block(), PAYLOAD=b"PASSold bytes!!!".hex())

	def mock(self, name, body, shell="bash"):
		path = self.tools / name
		path.write_text(f"#!/usr/bin/env {shell}\n{body}\n")
		path.chmod(0o755)

	def start(self, board, script, *args, **env):
		return subprocess.Popen(["bash", self.base / board / "scripts" / script, *args],
		                        cwd=self.base, env={**self.env, **env}, text=True,
		                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

	def check(self, board, script, *args, ok=True, **env):
		with self.start(board, script, *args, **env) as task:
			out, _ = task.communicate(timeout=10)
			self.assertEqual(task.returncode == 0, ok, out)
			return out

	def tearDown(self):
		self.assertEqual(list(self.tmp.iterdir()), [])

	def test_shell_syntax_and_safe_dispatch(self):
		for board in (TC, LINUM):
			for path in (self.base / board / "scripts").glob("*.sh"):
				subprocess.run(["bash", "-n", path], check=True)
				self.assertNotRegex(path.read_text(),
				                    r"\bpkill\b|fuser\s+-\w*k|hil_(serial|ramlog)_expect\.sh")

	def test_external_tas_flash_profiles(self):
		self.check(TC, "start-tas.sh", "-q")
		self.assertEqual(self.events.read_text(), "")
		out = self.check(TC, "flash.sh", "app", ULMK_FLASH_VERIFY="1", ULMK_OCD_CFG="other.cfg")
		lines = self.events.read_text().splitlines()
		self.assertEqual(len(lines), 3)
		self.assertTrue(all(line.startswith("tc275_lite_hil.cfg ") for line in lines))
		self.assertIn("flash erase_sector pflash0 0 0", lines[0])
		self.assertIn("flash write_image", lines[1])
		self.assertIn("verify_image", lines[1])
		self.assertIn("reset run", lines[2])
		self.assertIn("flash + start — done", out)
		self.tas.close()
		self.check(TC, "flash.sh", "app", ok=False)
		self.check(TC, "start-tas.sh", "-q", ok=False)

	def test_held_locks(self):
		for board in (TC, LINUM):
			fd = os.open(self.base / board, os.O_RDONLY)
			try:
				fcntl.flock(fd, fcntl.LOCK_EX)
				for script in ("flash.sh", "debug.sh", "hil-serial-capture.sh",
				               "hil-silicon-unit.sh"):
					out = self.check(board, script, "app", "PASS", ok=False)
					self.assertIn("session busy", out)
			finally:
				os.close(fd)
		self.assertEqual(self.events.read_text(), "")

	def test_invalid_settings_do_not_start_probes(self):
		self.check(TC, "flash.sh", "app", ok=False, ULMK_FLASH_TIMEOUT="0")
		self.check(TC, "start-tas.sh", ok=False, ULMK_TAS_PORT="0")
		self.rtt(ok=False, ULMK_HIL_SKIP_FLASH="invalid")
		self.assertEqual(self.events.read_text(), "")

	def test_busy_uart(self):
		for board in (TC, LINUM):
			self.check(board, "hil-serial-capture.sh", "app", ".", ok=False, BUSY="0")
		self.assertEqual(self.events.read_text(), "")

	def test_foreign_openocd_untouched(self):
		other = self.base / "openocd"
		other.symlink_to("/bin/sleep")
		with subprocess.Popen([other, "10"]) as foreign:
			try:
				for script in ("flash.sh", "debug.sh", "hil-release-run.sh"):
					out = self.check(TC, script, "app", ok=False)
					self.assertIn("OpenOCD already running", out)
					self.assertIsNone(foreign.poll())
				self.assertEqual(self.events.read_text(), "")
			finally:
				foreign.terminate()

	def test_flash_timeout_stops_own_child_and_unlocks(self):
		out = self.check(TC, "flash.sh", "app", ULMK_FLASH_TIMEOUT="0.3",
		                 BLOCK="write_image", ok=False)
		self.assertIn("FAIL: program", out)
		self.assertNotIn("reset run", self.events.read_text())
		self.assert_child_gone()
		self.check(TC, "flash.sh", "app")

	def test_tas_start_timeout_stops_child(self):
		self.tas.close()
		self.mock("tas_server", 'echo $$ >child; exec sleep 15')
		self.check(TC, "start-tas.sh", "-q", ULMK_TAS_WAIT_SECS="1", ok=False)
		self.assert_child_gone()

	def test_uart_after_start(self):
		self.check(TC, "hil-serial-capture.sh", "app", "PASS", "1", UART="PASS")
		log = self.events.read_text()
		self.assertLess(log.index("reset run"), log.index("OPEN UART"))
		self.assertLess(log.index("OPEN UART"), log.index("ulmk_release_run"))
		for board in (TC, LINUM):
			out = self.check(board, "hil-serial-capture.sh", "app", ".*", ".05", ok=False)
			self.assertIn("0 bytes", out)

	def test_no_capture_on_flash_failure(self):
		for phase in ("erase_sector", "write_image", "reset run"):
			out = self.check(TC, "hil-serial-capture.sh", "app", "PASS", ok=False, FAIL=phase)
			self.assertNotIn("flash + start — done", out)
			self.assertNotIn("OPEN UART", self.events.read_text())

	def test_uart_does_not_mask_release_failure(self):
		self.check(TC, "hil-serial-capture.sh", "app", "PASS", "1",
		           UART="PASS", FAIL="ulmk_release_run", ok=False)
		self.assertIn("OPEN UART", self.events.read_text())

	def test_debug_signal_and_release(self):
		cfg = self.base / TC / "openocd/tc275_lite_hil_smp.cfg"
		with self.start(TC, "debug.sh", ULMK_OCD_CFG=str(cfg)) as debug:
			try:
				for _ in range(100):
					if (self.base / "child").exists():
						break
					time.sleep(.03)
				time.sleep(.2)
				self.assertIsNone(debug.poll())
				self.check(TC, "flash.sh", "app", ok=False)
			finally:
				debug.terminate()
				out, _ = debug.communicate(timeout=9)
		self.assertIn("released target", out)
		lines = self.events.read_text().splitlines()
		self.assertIn("hil_smp.cfg", lines[0])
		self.assertIn("hil.cfg", lines[1])
		self.assertIn("ulmk_release_run", lines[1])
		self.assert_child_gone()

	def assert_child_gone(self):
		with self.assertRaises(ProcessLookupError):
			os.kill(int((self.base / "child").read_text()), 0)

	def test_debug_start_error_never_releases(self):
		self.check(TC, "debug.sh", ok=False, FAIL="gdb port")
		self.assertNotIn("ulmk_release_run", self.events.read_text())

	def test_debug_hotattach_and_release_error(self):
		cfg = self.base / TC / "openocd/tc275_lite_hotattach.cfg"
		self.check(TC, "debug.sh", ULMK_OCD_CFG=str(cfg), DETACH="1")
		self.assertNotIn("ulmk_release_run", self.events.read_text())
		out = self.check(TC, "debug.sh", DETACH="1", FAIL="ulmk_release_run", ok=False)
		self.assertIn("failed to release target", out)

	def test_ramlog_exit_and_child_cleanup(self):
		for rc in ("0", "1"):
			self.check(TC, "hil-silicon-unit.sh", "app", ok=rc == "0", GDB_RC=rc)
			self.assert_child_gone()

	def rtt(self, pattern="PASS", **env):
		return self.check(LINUM, "hil-rtt-capture.sh", "app", pattern, "0", **env)

	def test_rtt_flash_and_snapshot(self):
		self.rtt()
		self.assertIn("flash.jlink", self.events.read_text())
		self.rtt("old", ok=False)
		self.rtt("PASS", SNAP=control_block(rd=14, wr=2), PAYLOAD=b"SS............PA".hex())
		self.rtt("PASS", SNAP=control_block(rd=12, wr=0), PAYLOAD=b"............PASS".hex())

	def test_rtt_malformed(self):
		for cb in ("01", "00" * 64, control_block(size=0), control_block(size=4097),
		           control_block(address=0x2407ffff), control_block(channels=0),
		           control_block(wr=16), control_block(rd=16), control_block(wr=0)):
			with self.subTest(cb=cb):
				self.rtt(".*", ok=False, CB=cb, ULMK_HIL_SKIP_FLASH="1")
		self.rtt(ok=False, PAYLOAD=b"PASS".hex())
		self.rtt(ok=False, SNAP=control_block(address=0x24001004))

	def test_rtt_missing_and_failed_transfers(self):
		self.rtt("[", ok=False)
		self.rtt(ok=False, SYMBOL="00000000 B _SEGGER_RTT")
		self.assertEqual(self.events.read_text(), "")
		self.rtt(ok=False, FAIL="flash.jlink")
		self.assertNotIn("descriptor.bin", self.events.read_text())
		for name in ("descriptor.bin", "snapshot.bin", "payload.bin"):
			self.rtt(ok=False, FAIL=name)
			self.rtt(ok=False, MISS=name)


if __name__ == "__main__":
	unittest.main(verbosity=2)
