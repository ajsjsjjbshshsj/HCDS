#!/usr/bin/env bash
# Usage: bash nova/replay.sh /path/to/new-output-directory
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
export HW40_CONTEST=$(dirname "$here")
bench="$HW40_CONTEST/fusion/bench"
out=$1
mkdir "$out"
out=$(cd "$out" && pwd)
export HW40_CACHE="$out/cache"
cd "$out"
python3 -B "$here/package.py" "$out"
python3 -B "$HW40_CONTEST/duo/package.py" "$out"

for mode in duo v2 nova; do
    opts=()
    if [[ $mode != v2 ]]; then opts+=(--solution "$out/huawei40-$mode.zip"); fi
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite all --output "$mode.csv"
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite repeat --runs 2 --output "$mode-repeat.csv"
done
python3 -B "$bench/summarize.py" {duo,v2,nova}{,-repeat}.csv --mode nova --versus duo,v2 --prefix final
args=(--solver nova=huawei40-nova.zip --solver duo=huawei40-duo.zip --solver v2)
python3 -B "$here/fresh.py" "${args[@]}" --out fresh.csv
python3 -B "$bench/summarize.py" fresh.csv --mode nova --versus duo,v2 --prefix validation
python3 -B "$HW40_CONTEST/duo/unseen.py" "${args[@]}" --out unseen.csv
python3 -B "$bench/summarize.py" unseen.csv --mode nova --versus duo,v2 --prefix previous
python3 -B "$HW40_CONTEST/duo/stress.py" "${args[@]}" --out stress.csv --repeat 3

for key in SPILL SPARSE RACE SWEEP; do
    mode="no-${key,,}"
    python3 -B "$bench/compare.py" --mode "$mode" --solution huawei40-nova.zip --suite all \
        --flags="-DNOVA_NO_$key" --output "$mode.csv"
done
python3 -B "$bench/summarize.py" nova.csv no-*.csv --mode nova \
    --versus no-spill,no-sparse,no-race,no-sweep --prefix ablation
python3 -B "$bench/compare.py" --mode equal --solution huawei40-nova.zip --suite all \
    --flags=-DFUSION_LIMIT=0.515 --output equal.csv
python3 -B "$bench/summarize.py" {nova,duo,v2,equal}.csv --mode equal --versus nova,duo,v2 --prefix budget

for mode in nova duo v2; do
    opts=()
    if [[ $mode != v2 ]]; then opts+=(--solution "$out/huawei40-$mode.zip"); fi
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite all --runs 3 \
        --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short|memory-02|small-(08|10)' --output "hot-$mode.csv"
done
python3 -B "$bench/summarize.py" hot-{nova,duo,v2}.csv --mode nova --versus duo,v2 --prefix hot

ext="$HW40_CONTEST/fusion/special"
judge="$out/judge"
"${CXX:-g++}" ${CXXFLAGS:-} -std=c++17 -O2 "$HW40_CONTEST"/src/{local,judge,problem,baseline}.cpp -o "$judge"
for mode in nova duo v2; do
    src="huawei40-$mode.zip"
    if [[ $mode == v2 ]]; then src="${HW40_INPUT:-/mnt/f/Downloads}/Solution_v2.zip"; fi
    python3 -B -c 'import sys, zipfile; sys.stdout.buffer.write(zipfile.ZipFile(sys.argv[1]).read("Solution.cpp"))' "$src" |
        "${CXX:-g++}" ${CXXFLAGS:-} -std=c++17 -O2 -x c++ - -o "$mode"
done
args=(--judge "$judge" --solver nova=./nova --solver duo=./duo --solver v2=./v2 --lock "$HW40_CACHE/timing.lock")
python3 -B "$ext/special.py" "${args[@]}" --suite ABCDEFX --out edge.csv
python3 -B "$ext/special.py" "${args[@]}" --suite I --timeout 40 --out idle.csv
python3 -B "$ext/special.py" --judge "$judge" --solver nova=./nova --single-cpu --repeats 3 --suite I --timeout 40 --out pin.csv

python3 -B "$here/same_run.py" huawei40-nova.zip stages.csv
python3 -B "$here/report.py" "$out"
