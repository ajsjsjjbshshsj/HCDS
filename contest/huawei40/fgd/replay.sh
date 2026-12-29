#!/usr/bin/env bash
# Use a fresh output directory. Each measured command can also be run serially.
set -euo pipefail
F=$(cd "$(dirname "$0")" && pwd)
export HW40_CONTEST=$(dirname "$F")
D=$HW40_CONTEST
B=$D/fusion/bench
export HW40_INPUT=${HW40_INPUT:-/mnt/f/Downloads}
mkdir "$1"
cd "$1"
export HW40_CACHE="$PWD/cache"
primary=${PRIMARY_CPUS:-$(awk '/^Cpus_allowed_list/ {print $2}' /proc/self/status)}
secondary=${SECONDARY_CPUS:-$primary}
python3 -B "$D/duo/package.py" .
python3 -B "$F/package.py" .
python3 -B "$F/check_invariants.py" --duo huawei40-duo.zip --fgd huawei40-duo-fgd.zip --behavior
for mode in duo v2 fgd; do
    opts=(--mode "$mode")
    if [[ $mode == duo ]]; then opts+=(--solution huawei40-duo.zip); fi
    if [[ $mode == fgd ]]; then opts+=(--solution huawei40-duo-fgd.zip); fi
    taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite all --output "$mode.csv"
    taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite repeat --runs 2 --output "$mode-repeat.csv"
    taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite all --runs 3 \
        --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short|memory-02|small-(08|10)' \
        --output "hot-$mode.csv"
done
python3 -B "$B/summarize.py" {fgd,duo,v2}{,-repeat}.csv --mode fgd --versus duo,v2 --prefix final
python3 -B "$B/summarize.py" hot-{fgd,duo,v2}.csv --mode fgd --versus duo,v2 --prefix hot
C=$primary
args=(--solver fgd=huawei40-duo-fgd.zip --solver duo=huawei40-duo.zip --solver v2)
runset() {
    tag=$1
    shift
    taskset -c "$C" python3 -B "$@" "${args[@]}" --out "$tag.csv" >"$tag.log" 2>&1 || { tail -25 "$tag.log"; exit 1; }
    wc -l "$tag.csv"
}
runset previous "$D/duo/unseen.py"
runset validation "$F/fresh.py" --offset 0
runset new "$F/fresh.py" --offset 200000
runset holdout "$F/fresh.py" --offset 400000
runset stress "$D/duo/stress.py" --repeat 3
for group in previous validation new holdout; do
    python3 -B "$B/summarize.py" "$group.csv" --mode fgd --versus duo,v2 --prefix "$group"
done
for n in 1 2 3 4 5 off; do
  if [[ $n == 5 || $n == off ]]; then C=$primary; else C=$secondary; fi
  mode=no-p$n
  opt=-DFGD_NO_P$n
  if [[ "$n" == off ]]; then mode=off; opt=-DFGD_OFF; fi
  taskset -c "$C" python3 -B "$B/compare.py" --mode "$mode" --solution huawei40-duo-fgd.zip --suite all --flags="$opt" --output "$mode.csv"
done
python3 -B "$B/summarize.py" fgd.csv no-p{1..5}.csv off.csv --mode fgd --versus no-p1,no-p2,no-p3,no-p4,no-p5,off --prefix ablation
C=$secondary
taskset -c "$C" python3 -B "$F/paired.py" huawei40-duo-fgd.zip paired.csv
PYTHONPATH="$B" python3 -B - <<'PY'
from native import prepare
from pathlib import Path
for mode,path in [('duo','huawei40-duo.zip'),('fgd','huawei40-duo-fgd.zip'),('v2',None)]:
    programs=prepare(mode,Path(path) if path else None)
    Path(mode).symlink_to(programs[mode][0])
Path('judge').symlink_to(programs['judge'][0])
PY
special="$D/fusion/special/special.py"
common=(--judge "$PWD/judge" --contest "$D" --solver "fgd=$PWD/fgd" --lock "$HW40_CACHE/timing.lock")
others=(--solver "duo=$PWD/duo" --solver "v2=$PWD/v2")
taskset -c "$C" python3 -B "$special" "${common[@]}" "${others[@]}" --suite ABCDEFX --out edge.csv > edge.log || { tail edge.log; exit 1; }
tail -2 edge.log
python3 -B "$special" "${common[@]}" "${others[@]}" --suite I --timeout 60 --out idle.csv
python3 -B "$special" "${common[@]}" --suite I --single-cpu --timeout 60 --repeats 3 --out pin.csv
taskset -c "$primary" python3 -B "$F/same_run.py" huawei40-duo-fgd.zip stages.csv
python3 -B "$F/report.py" "$PWD"
