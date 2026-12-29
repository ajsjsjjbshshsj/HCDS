#!/usr/bin/env bash
# Run from a Linux checkout. Set HW40_INPUT to the reference attachments.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
export HW40_CONTEST=$(dirname "$here")
bench="$HW40_CONTEST/fusion/bench"
out=$1
mkdir "$out"
out=$(cd "$out" && pwd)
export HW40_CACHE="$out/cache"
export HW40_INPUT="${HW40_INPUT:-/mnt/f/Downloads}"
nova="${HW40_NOVA:-$HW40_INPUT/huawei40-nova.zip}"
cd "$out"
python3 -B "$here/package.py" "$out"
python3 -B "$HW40_CONTEST/duo/package.py" "$out"
python3 -B "$here/check_online.py" --duo huawei40-duo.zip --plus huawei40-duo-plus.zip --behavior
python3 -B - "$nova" <<'PY'
from hashlib import sha256
import sys
import zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    assert z.namelist() == ["Solution.cpp"]
    assert sha256(z.read("Solution.cpp")).hexdigest() == "cf89fe99a5d70769170c996147f8f6f89bcf3c27e75b63fd07bdca5c814b0479"
PY

# Sequential by default. Set the two optional Linux CPU masks to reproduce the
# paired comparisons with the same CPU sets as the original WSL measurement.
primary=()
secondary=()
if [[ -n ${PRIMARY_CPUS:-} ]]; then primary=(taskset -c "$PRIMARY_CPUS"); fi
if [[ -n ${SECONDARY_CPUS:-} ]]; then secondary=(taskset -c "$SECONDARY_CPUS"); fi
refs=duo,nova,v2
plus=huawei40-duo-plus.zip
args=(--solver "plus=$plus" --solver duo=huawei40-duo.zip --solver "nova=$nova" --solver v2)
for mode in duo nova v2 plus; do
    opts=(--mode "$mode")
    case "$mode" in
        plus) opts+=(--solution "$plus");;
        duo) opts+=(--solution huawei40-duo.zip);;
        nova) opts+=(--solution "$nova");;
    esac
    "${primary[@]}" python3 -B "$bench/compare.py" "${opts[@]}" --suite all --output "$mode.csv"
    "${primary[@]}" python3 -B "$bench/compare.py" "${opts[@]}" --suite repeat --runs 2 --output "$mode-repeat.csv"
    "${secondary[@]}" python3 -B "$bench/compare.py" "${opts[@]}" --suite all --runs 3 \
        --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short|memory-02|small-(08|10)' \
        --output "hot-$mode.csv"
done
python3 -B "$bench/summarize.py" {duo,nova,v2,plus}{,-repeat}.csv --mode plus --versus "$refs" --prefix final
python3 -B "$bench/summarize.py" hot-{plus,nova,duo,v2}.csv --mode plus --versus "$refs" --prefix hot
for k in RACE SWEEP BOTH; do
    m="no-${k,,}"
    opt="-DPLUS_NO_$k"
    if [[ $k == BOTH ]]; then opt="-DPLUS_NO_RACE -DPLUS_NO_SWEEP"; fi
    "${primary[@]}" python3 -B "$bench/compare.py" --mode "$m" --solution "$plus" --suite all \
        --flags="$opt" --output "$m.csv"
done
python3 -B "$bench/summarize.py" plus.csv no-*.csv --mode plus --versus no-race,no-sweep,no-both --prefix ablation
"${primary[@]}" python3 -B "$here/same_run.py" "$plus" stages.csv
"${secondary[@]}" python3 -B "$HW40_CONTEST/duo/unseen.py" "${args[@]}" --out unseen.csv
"${secondary[@]}" python3 -B "$here/fresh.py" "${args[@]}" --out fresh.csv
"${secondary[@]}" python3 -B "$here/fresh.py" "${args[@]}" --new-seeds --out new.csv
python3 -B "$bench/summarize.py" unseen.csv --mode plus --versus "$refs" --prefix previous
python3 -B "$bench/summarize.py" fresh.csv --mode plus --versus "$refs" --prefix validation
python3 -B "$bench/summarize.py" new.csv --mode plus --versus "$refs" --prefix holdout
"${secondary[@]}" python3 -B "$HW40_CONTEST/duo/stress.py" "${args[@]}" --out stress.csv --repeat 3

# Look up verified binaries by compiler flags and source hash.
PYTHONPATH="$bench" python3 -B - "$nova" <<'PY'
from native import prepare
from pathlib import Path
import sys
for mode, path in [('duo','huawei40-duo.zip'), ('nova',sys.argv[1]), ('plus','huawei40-duo-plus.zip'), ('v2', None)]:
    programs = prepare(mode, Path(path) if path else None)
    Path(mode).symlink_to(programs[mode][0])
Path("judge").symlink_to(programs["judge"][0])
PY
special="$HW40_CONTEST/fusion/special/special.py"
common=(--judge "$out/judge" --solver "plus=$out/plus" --lock "$HW40_CACHE/timing.lock")
others=(--solver "duo=$out/duo" --solver "nova=$out/nova" --solver "v2=$out/v2")
"${secondary[@]}" python3 -B "$special" "${common[@]}" "${others[@]}" --suite ABCDEFX --out edge.csv
python3 -B "$special" "${common[@]}" "${others[@]}" --suite I --timeout 40 --out idle.csv
python3 -B "$special" "${common[@]}" --suite I --single-cpu --timeout 40 --repeats 3 --out pin.csv
python3 -B "$here/report.py" "$out"
