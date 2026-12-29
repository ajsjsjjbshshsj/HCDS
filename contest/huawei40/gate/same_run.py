"""Counterfactuals at the same committed prefix. For attribution, not CPU timing."""
import argparse
import csv
import fcntl
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "fusion/bench"))
from native import CACHE, prepare
from workloads import dataset, encode


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("zip", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    if not __debug__:
        cli.error("Python assertions required")
    CACHE.mkdir(parents=True, exist_ok=True)
    with (CACHE / "timing.lock").open("a") as lock, tempfile.TemporaryDirectory() as tmp:
        fcntl.flock(lock, fcntl.LOCK_EX)
        exe, source = prepare("stages", args.zip, "-DFGD_STATS -DGATE_TRACE")["stages"]
        with args.output.open("x", newline="") as f:
            writer = None
            count = 0
            for suite, group, tag, _, case in dataset(Path(tmp), "all"):
                # Feed the exact protocol transcript without waiting on the pipe.
                payload = encode(case).encode()
                result = subprocess.run([exe], input=payload, capture_output=True, timeout=12, check=True)
                checked = case.check(result.stdout.decode())
                stats = dict(re.findall(r"(fgd_before|fgd_after|pre_rescue)=([0-9]+)", result.stderr.decode()))
                before = int(stats["fgd_before"])
                after = int(stats["fgd_after"])
                prior = int(stats["pre_rescue"])
                cost = checked["V"]
                assert before >= after >= prior >= cost, (tag, before, after, prior, cost)
                row = dict(suite=suite, group=group, tag=tag, gate_before=before, gate_after=after, pre_rescue=prior, final=cost,
                           gate_gain=before-after, rescue_gain=prior-cost, source_sha256=source,
                           input_sha256=hashlib.sha256(payload).hexdigest())
                if writer is None:
                    writer = csv.DictWriter(f, fieldnames=list(row), lineterminator="\n")
                    writer.writeheader()
                writer.writerow(row)
                count += 1
            assert count == 122
            print("Verified", count, "stage traces")


if __name__ == "__main__":
    main()
