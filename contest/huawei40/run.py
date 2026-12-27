"""Connect the local C++ judge and an interactive solution using two OS pipes."""

import argparse
import subprocess
import sys
import tempfile
import time


def play(args):
    # Keep Python off the per-step path. A file also prevents a full diagnostic
    # pipe from deadlocking the judge while the parent waits for the solver.
    command = [args.judge, args.case, "--interact"]
    if args.save:
        command.append(args.save)
    with tempfile.TemporaryFile() as log:
        judge = subprocess.Popen(
            command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log
        )
        solver = None
        try:
            deadline = time.monotonic() + args.timeout
            solver = subprocess.Popen(args.solution, stdin=judge.stdout, stdout=judge.stdin)
            judge.stdout.close()
            judge.stdin.close()
            solver.wait(timeout=max(0, deadline - time.monotonic()))
            judge.wait(timeout=max(0, deadline - time.monotonic()))
        finally:
            for proc in (solver, judge):
                if proc is not None and proc.poll() is None:
                    proc.kill()
                    proc.wait()
            judge.stdout.close()
            judge.stdin.close()
        log.seek(0)
        if solver.returncode and not judge.returncode:
            print(f"INVALID score=0 solver exited {solver.returncode}", file=sys.stderr)
            return 1
        sys.stdout.buffer.write(log.read())
        return judge.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--timeout", type=float, default=30, help="wall-clock hang guard (s)")
    parser.add_argument("--save", help="new file for replayable replies")
    parser.add_argument("judge")
    parser.add_argument("case")
    parser.add_argument("solution", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if not args.solution or args.timeout <= 0:
        parser.error("supply a solution command and a positive timeout")
    try:
        return play(args)
    except subprocess.TimeoutExpired:
        print("INVALID score=0 wall timeout (missing flush or exit?)", file=sys.stderr)
        return 1
    except OSError as error:
        print(f"local runner: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
