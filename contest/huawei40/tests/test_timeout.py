"""Lockstep framing tests. The watchdog detects hangs, not CPU limit violations."""

import os
from pathlib import Path
from queue import Empty, Queue
import subprocess
from threading import Thread, Timer
import unittest


NAME = os.environ.get("HW40_SOLVER", "hw40_fast_submission")
BINARY = Path(os.environ.get("HW40_BUILD", "build-fast")) / (NAME + (".exe" if os.name == "nt" else ""))


class Lockstep(unittest.TestCase):
    def exchange(self, header, rounds, nodes, deadline):
        chunks = Queue()
        seen = set()
        with subprocess.Popen([BINARY], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
            # A reader thread also works on Windows pipes. Observe partial
            # output bytes before a newline and keep draining large replies.
            def drain():
                while data := proc.stdout.read1(65536):
                    chunks.put(data)
                chunks.put(b"")

            reader = Thread(target=drain)
            watchdog = Timer(12, proc.kill)
            reader.start()
            watchdog.start()
            try:
                proc.stdin.write(header)
                for tick, (visible, first, last) in enumerate(rounds):
                    proc.stdin.write(first)
                    proc.stdin.flush()
                    with self.assertRaises(Empty, msg=f"early output at tick {tick}"):
                        chunks.get(timeout=0.05)
                    proc.stdin.write(last)
                    proc.stdin.flush()
                    data = bytearray()
                    count = None
                    lines = 0
                    while count is None or lines < 1 + count:
                        chunk = chunks.get(timeout=8)
                        self.assertTrue(chunk, f"EOF inside reply at tick {tick}")
                        data.extend(chunk)
                        lines += chunk.count(b"\n")
                        if lines and count is None:
                            top = data.partition(b"\n")[0]
                            self.assertRegex(top, rb"^[0-9]+\r?$")
                            count = int(top)
                            self.assertLessEqual(count, visible * nodes - len(seen))
                    self.assertTrue(data.endswith(b"\n"))
                    self.assertEqual(lines, count + 1)
                    for line in data.split(b"\n")[1:-1]:
                        self.assertRegex(line, rb"^[0-9]+( [0-9]+){3}\r?$")
                        job, node, start, card = map(int, line.split())
                        self.assertTrue(1 <= job <= visible and 1 <= node <= nodes)
                        self.assertTrue(tick < start <= deadline and 1 <= card <= 2)
                        self.assertNotIn((job, node), seen)
                        seen.add((job, node))
                self.assertEqual(len(seen), rounds[-1][0] * nodes)
                # Keep stdin open. The solver must exit without another tick.
                self.assertEqual(proc.wait(timeout=4), 0)
                self.assertEqual(chunks.get(timeout=2), b"", "unexpected trailing output")
            finally:
                watchdog.cancel()
                if proc.poll() is None:
                    proc.kill()
                reader.join(timeout=2)

    def test_incomplete_turns_and_space_terminator(self):
        # Split inside the arrival count or the graph. A single space after
        # the last field suffices to finish a reply without another read.
        self.exchange(b"2 2 1\r\n20 10\n", [
            (0, b"0 ", b"0 "),
            (1, b"\r\n1 1\n1 2 1\r\n2 1\n1 2 ", b"10 "),
            (1, b"\n2 ", b"0\r\n"),
            (2, b"3 1\r\n2 2 1\n1 1\r\n1 2 1", b"0 "),
        ], nodes=2, deadline=8)

    def test_tolerate_control_separators(self):
        # Alternate framing only. These are not assumed in the official data.
        self.exchange(b"1 2 1\n5 3\n", [
            (0, b"0 ", b"0\0\n"),
            (1, b"1\v1\n1 2 1\n1 1\n1 2 ", b"1\f"),
        ], nodes=2, deadline=3)

    def test_larger_than_io_buffers(self):
        # 10,000 decisions, even the shortest valid output exceeds 64 KiB.
        chain = " ".join(["1"] * 500) + "\n" + "".join(f"{i} {i+1} 1\n" for i in range(1, 500))
        data = ("0 20\n" + "".join(f"{i} 500 499\n{chain}" for i in range(1, 21))).encode()
        cut = 65536
        self.assertGreater(len(data), cut)
        self.exchange(b"20 2 8\n10000 10000\n", [(20, data[:cut], data[cut:])],
                      nodes=500, deadline=10000)


if __name__ == "__main__":
    unittest.main()
