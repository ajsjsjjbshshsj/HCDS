"""Connect the local C++ judge and an interactive solution using two OS pipes."""

import argparse
import os
import subprocess
import sys
import tempfile
import time


def measure_solver(solver, deadline, single_cpu, profile_start=None):
    # Reap this PID specifically: RUSAGE_CHILDREN also includes earlier children
    # of a process that exec'ed the launcher, spoiling the maximum RSS reading.
    while True:
        pid, status, usage = os.wait4(solver.pid, os.WNOHANG)
        if pid:
            solver.returncode = os.waitstatus_to_exitcode(status)
            break
        if time.monotonic() >= deadline:
            raise subprocess.TimeoutExpired(solver.args, 0)
        time.sleep(0.005)
    user, system = usage.ru_utime, usage.ru_stime
    if profile_start is not None:
        print(f"wall_s={time.monotonic() - profile_start:.6f} "
              f"voluntary={usage.ru_nvcsw} involuntary={usage.ru_nivcsw}", file=sys.stderr)
    print(f"solver user_s={user:.6f} system_s={system:.6f} "
          f"cpu_s={user + system:.6f} rss_kib={usage.ru_maxrss} "
          f"affinity={'single' if single_cpu else 'inherited'}", file=sys.stderr)


def play(args):
    # Keep Python off the per-step path. A file also prevents a full diagnostic
    # pipe from deadlocking the judge while the parent waits for the solver.
    command = [args.judge, args.case, "--interact"]
    if args.save:
        command.append(args.save)
    if args.single_cpu:
        # Optional local diagnostic. Both children inherit the launcher's mask.
        # The contest solution never sets or observes CPU affinity.
        os.sched_setaffinity(0, {min(os.sched_getaffinity(0))})
    with tempfile.TemporaryFile() as log:
        judge = subprocess.Popen(
            command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log
        )
        solver = None
        try:
            start = time.monotonic()
            deadline = start + args.timeout
            solver = subprocess.Popen(args.solution, stdin=judge.stdout, stdout=judge.stdin)
            judge.stdout.close()
            judge.stdin.close()
            if args.measure:
                measure_solver(solver, deadline, args.single_cpu, start if args.profile else None)
            else:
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
    parser.add_argument("--measure", action="store_true",
                        help="Linux: print child CPU and maximum RSS to stderr")
    parser.add_argument("--profile", action="store_true",
                        help="also include elapsed seconds and solver context switches in --measure")
    parser.add_argument("--single-cpu", action="store_true",
                        help="Linux diagnostic: launch judge and solver on one allowed CPU")
    parser.add_argument("judge")
    parser.add_argument("case")
    parser.add_argument("solution", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.profile and not args.measure:
        parser.error("--profile requires --measure")
    if (args.measure or args.single_cpu) and not sys.platform.startswith("linux"):
        parser.error("--measure and --single-cpu require Linux")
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
