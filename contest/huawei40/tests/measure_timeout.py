"""Linux-only paired pipe timings. CPU and elapsed times refer to different limits."""

import argparse
import csv
from pathlib import Path
import subprocess
import sys
import tempfile

from compare import ROOT
from measure_p2 import inputs
from measure_p3 import limits


def run(judge, case, program):
    cmd = [sys.executable, ROOT / 'run.py', '--measure', '--profile', judge, case, program]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
    if p.returncode or not p.stdout.startswith('VALID '):
        raise RuntimeError(f'{case.name} {program} failed: {p.stdout} {p.stderr}')
    raw = dict(item.split('=', 1) for item in p.stderr.split() if '=' in item)
    keys = ['user_s', 'system_s', 'cpu_s', 'wall_s', 'voluntary', 'involuntary', 'rss_kib']
    return {**{k: raw[k] for k in keys}, 'within_1s': int(float(raw['cpu_s']) <= 1)}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('build', type=Path)
    p.add_argument('csv', type=Path)
    p.add_argument('--p1', type=Path, help='original P1 executable, distinct from P1.1')
    p.add_argument('--peer', type=Path, help='optional external control executable')
    p.add_argument('--compare-wire', action='store_true',
                   help='restrict project programs to fast and wire')
    p.add_argument('--focus', nargs='+', default=['old_sample', 'gap', 'idle', 'burst', 'stress_wide',
                                                 'stress_dense', 'stress_many'])
    p.add_argument('--repeats', type=int, default=1)
    args = p.parse_args()
    if not sys.platform.startswith('linux') or args.repeats < 1:
        p.error('use Linux and a positive repeat count')
    commands = {label: args.build / f'hw40_{name}_submission'
                for label, name in [('fast', 'fast'), ('p1-1', 'p1'), ('p2', 'p2'), ('p3', 'p3')]}
    if args.compare_wire:
        commands = {'fast': commands['fast'], 'wire': args.build / 'hw40_wire_submission'}
    elif args.p1:
        commands['p1'] = args.p1.resolve()
    if args.peer:
        commands['peer'] = args.peer.resolve()
    modes = list(commands)
    special = dict(limits())
    with tempfile.TemporaryDirectory() as temp, args.csv.open('x', newline='') as out:
        writer = csv.DictWriter(out, lineterminator='\n', fieldnames=[
            'case', 'repeat', 'mode', 'user_s', 'system_s', 'cpu_s', 'wall_s',
            'voluntary', 'involuntary', 'rss_kib', 'within_1s'])
        writer.writeheader()
        for index, name in enumerate(args.focus):
            case = Path(temp) / 'input.in'
            text = special[name] if name in special else inputs([name])[name]
            case.write_bytes(text.encode('ascii'))
            for trial in range(args.repeats):
                offset = (index + trial) % len(modes)
                for mode in modes[offset:] + modes[:offset]:
                    data = run(args.build / 'hw40_judge', case, commands[mode])
                    writer.writerow(dict(case=name, repeat=trial, mode=mode, **data))
                    out.flush()
                    print(name, trial, mode, data['cpu_s'], data['wall_s'], flush=True)


if __name__ == '__main__':
    main()
