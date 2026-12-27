"""Exercise the ZIP entry point with strict turn-taking and real pipe descriptors."""
import os
from pathlib import Path
import subprocess
import sys
import time
import unittest

DEFAULT = os.environ.get("HW40_SOLVER", "hw40_p1_submission") + (".exe" if os.name == "nt" else "")
BINARY = Path(os.environ.get("HW40_BUILD", "build-p1")) / DEFAULT
HEADER = b"1 1 1\n1\n"
GRAPH = b"1 2 1\n1 1\n1 2 1\n"


def answer(t):
    return f"2\n1 1 {t + 1} 1\n1 2 {t + 2} 1\n".encode()


class Transport(unittest.TestCase):
    def test_extra_launcher_arguments(self):
        run = subprocess.run([BINARY, "0", "input"], input=HEADER + b"0 1\n" + GRAPH,
                             capture_output=True, timeout=4)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.splitlines(), answer(0).splitlines())

    def test_silent_gap_with_pending_finish(self):
        # A peer that only issues a later tick must never receive a reply for
        # a skipped tick. Release the completed root before admitting job 2.
        data = (b"2 1 1\n1\n0 1\n" + GRAPH + b"8 1\n2 2 1\n1 1\n1 2 1\n")
        run = subprocess.run([BINARY], input=data, capture_output=True, timeout=4)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.splitlines(),
                         [b"1", b"1 1 1 1", b"3", b"1 2 9 1", b"2 1 10 1", b"2 2 11 1"])

    def test_quiet_ticks_and_exit_without_eof(self):
        with subprocess.Popen([BINARY], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as proc:
            try:
                proc.stdin.write(HEADER)
                for tick in range(1005):
                    proc.stdin.write(f"{tick} 0\n".encode())
                    proc.stdin.flush()
                    self.assertEqual(proc.stdout.readline().strip(), b"0")
                proc.stdin.write(b"1005 1\n" + GRAPH)
                proc.stdin.flush()
                self.assertEqual(proc.wait(timeout=3), 0)
                self.assertEqual(proc.stdout.read().splitlines(), answer(1005).splitlines())
            finally:
                if proc.poll() is None:
                    proc.kill()

    def test_backwards_time_rejected(self):
        run = subprocess.run([BINARY], input=HEADER + b"0 0\n0 1\n" + GRAPH,
                             capture_output=True, timeout=4)
        self.assertNotEqual(run.returncode, 0)
        self.assertEqual(run.stdout.splitlines(), [b"0"])

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux pipes")
    def test_nonblocking_fragmented_input(self):
        rd, wr = os.pipe()
        os.set_blocking(rd, False)
        with os.fdopen(rd, "rb") as source, os.fdopen(wr, "wb", buffering=0) as dest:
            dest.write(HEADER + b"123")
            with subprocess.Popen([BINARY], stdin=source, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE) as proc:
                try:
                    time.sleep(.1)
                    self.assertIsNone(proc.poll(), "exited while waiting for the rest of a tick")
                    dest.write(b"45 1\n" + GRAPH)
                    out, err = proc.communicate(timeout=3)
                    self.assertEqual(proc.returncode, 0, err)
                    self.assertEqual(out, answer(12345))
                finally:
                    if proc.poll() is None:
                        proc.kill()

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux pipes")
    def test_nonblocking_full_output(self):
        import fcntl
        rd, wr = os.pipe()
        os.set_blocking(wr, False)
        with os.fdopen(rd, "rb", buffering=0) as source, os.fdopen(wr, "wb") as sink:
            size = fcntl.fcntl(wr, fcntl.F_GETPIPE_SZ)
            self.assertEqual(os.write(wr, b"x" * size), size)
            with subprocess.Popen([BINARY], stdin=subprocess.PIPE, stdout=sink,
                                  stderr=subprocess.PIPE) as proc:
                try:
                    proc.stdin.write(HEADER + b"0 1\n" + GRAPH)
                    proc.stdin.flush()
                    time.sleep(.1)
                    self.assertIsNone(proc.poll(), "exited while the reply pipe was full")
                    self.assertEqual(len(source.read(size)), size)
                    self.assertEqual(proc.wait(timeout=3), 0)
                    self.assertEqual(source.read(128), answer(0))
                finally:
                    if proc.poll() is None:
                        proc.kill()


if __name__ == "__main__":
    unittest.main()
