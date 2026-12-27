#!/usr/bin/env bash
# Usage: bash duo/replay.sh /path/to/new-output-directory
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
export HW40_CONTEST=$(dirname "$here")
bench="$HW40_CONTEST/fusion/bench"
out=$1
mkdir "$out"
out=$(cd "$out" && pwd)
export HW40_CACHE="$out/cache"
mkdir "$out/src"
cd "$out"
python3 -B "$here/package.py" "$out"
python3 -B "$HW40_CONTEST/fusion/package.py" "$out"

for mode in fusion v2 duo; do
    opts=()
    if [[ $mode != v2 ]]; then opts+=(--solution "$out/huawei40-$mode.zip"); fi
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite all --output "$mode.csv"
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite repeat --runs 2 --output "$mode-repeat.csv"
done
python3 -B "$bench/summarize.py" {fusion,v2,duo}{,-repeat}.csv --mode duo --versus fusion,v2 --prefix final
args=(--solver duo=huawei40-duo.zip --solver fusion=huawei40-fusion.zip --solver v2)
python3 -B "$here/unseen.py" "${args[@]}" --out unseen.csv
python3 -B "$bench/summarize.py" unseen.csv --mode duo --versus fusion,v2 --prefix unseen
python3 -B "$here/stress.py" "${args[@]}" --out stress.csv --repeat 3

for variant in core adapt gate ids joint pilot stream; do
    mkdir "src/$variant"
    cp "$here/Solution.cpp" "src/$variant/Solution.cpp"
    (cd "src/$variant" && GIT_CEILING_DIRECTORIES="$out" git -c core.autocrlf=false apply --unidiff-zero "$here/variants/$variant.patch")
done
for mode in off ids adapt gate stream demand joint; do
    src="src/$mode/Solution.cpp"
    if [[ $mode == off ]]; then src=src/core/Solution.cpp; fi
    if [[ $mode == demand ]]; then src="$here/Solution.cpp"; fi
    python3 -B "$bench/compare.py" --solution "$src" --flags=-DFUSION_STATS --mode "$mode" --suite all --output "$mode.csv"
    if [[ $mode != off ]]; then
        python3 -B "$bench/summarize.py" off.csv "$mode.csv" --mode "$mode" --versus off --prefix "ab-$mode"
    fi
done
python3 -B "$here/ablate.py" {off,ids,adapt,gate,stream,demand,joint}.csv --out stages.csv
for i in 1 2 3 4; do
    python3 -B "$bench/compare.py" --solution src/pilot/Solution.cpp --flags="-DFUSION_STATS -DDUO_POLICY=$i" \
        --mode "p$i" --suite all --only 'small-|extra-|train-|holdout-' --output "p$i.csv"
    python3 -B "$bench/summarize.py" off.csv "p$i.csv" --mode "p$i" --versus off --prefix "ab-p$i"
done
for mode in demand joint; do
    src="$here/Solution.cpp"
    if [[ $mode == joint ]]; then src=src/joint/Solution.cpp; fi
    python3 -B "$bench/compare.py" --solution "$src" --flags=-DFUSION_STATS --mode "$mode" --suite all \
        --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short' --runs 3 --output "$mode-recheck.csv"
done

for mode in duo fusion v2; do
    opts=()
    if [[ $mode != v2 ]]; then opts+=(--solution "$out/huawei40-$mode.zip"); fi
    python3 -B "$bench/compare.py" "${opts[@]}" --mode "$mode" --suite all --runs 3 \
        --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short' --output "hot-$mode.csv"
done
python3 -B "$bench/summarize.py" hot-{fusion,v2,duo}.csv --mode duo --versus fusion,v2 --prefix hot

ext="$HW40_CONTEST/fusion/special"
judge="$out/judge"
"${CXX:-g++}" ${CXXFLAGS:-} -std=c++17 -O2 "$HW40_CONTEST"/src/{local,judge,problem,baseline}.cpp -o "$judge"
for mode in duo fusion v2; do
    src="huawei40-$mode.zip"
    if [[ $mode == v2 ]]; then src="${HW40_INPUT:-/mnt/f/Downloads}/Solution_v2.zip"; fi
    python3 -B -c 'import sys, zipfile; sys.stdout.buffer.write(zipfile.ZipFile(sys.argv[1]).read("Solution.cpp"))' "$src" |
        "${CXX:-g++}" ${CXXFLAGS:-} -std=c++17 -O2 -x c++ - -o "$mode"
done
args=(--judge "$judge" --solver duo=./duo --solver fusion=./fusion --solver v2=./v2 --lock "$HW40_CACHE/timing.lock")
python3 -B "$ext/special.py" "${args[@]}" --suite ABCDEFX --out edge.csv
python3 -B "$ext/special.py" "${args[@]}" --suite I --timeout 40 --out idle.csv
python3 -B "$ext/special.py" --judge "$judge" --solver duo=./duo --single-cpu --repeats 3 --suite I --timeout 40 --out pin.csv
