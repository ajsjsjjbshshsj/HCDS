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
python3 -B "$D/fgd/package.py" .
python3 -B "$D/fgd/check_invariants.py" --duo huawei40-duo.zip --fgd huawei40-duo-gate.zip --behavior
weak=$(python3 -B - "$D" <<'PY'
from pathlib import Path
import csv,re,sys
tags=[r['tag'] for r in csv.DictReader((Path(sys.argv[1])/'fgd/results/prior39.csv').open()) if int(r['prior37']) and float(r['fgd_V'])>float(r['v2_V'])]
assert len(tags)==35
print("^("+"|".join(map(re.escape, tags))+")$")
PY
)
for mode in fgd duo v2 gate; do
 opts=(--mode "$mode")
 if [[ $mode == fgd ]];then opts+=(--solution huawei40-duo-fgd.zip);fi
 if [[ $mode == gate ]];then opts+=(--solution huawei40-duo-gate.zip);fi
 if [[ $mode == duo ]];then opts+=(--solution huawei40-duo.zip);fi
 taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite all --output "$mode.csv" >"$mode.log" 2>&1 || { tail "$mode.log";exit 1; }
 taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite repeat --runs 2 --output "$mode-repeat.csv" >>"$mode.log" 2>&1
 taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite all --runs 3 --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short|memory-02|small-(08|10)' --output "hot-$mode.csv" >>"$mode.log" 2>&1
 taskset -c "$primary" python3 -B "$B/compare.py" "${opts[@]}" --suite all --runs 3 --only "$weak" --output "weak-$mode.csv" >>"$mode.log" 2>&1
 wc -l "weak-$mode.csv" "$mode.csv" "$mode-repeat.csv" "hot-$mode.csv"
done
C=$primary
taskset -c "$C" python3 -B "$F/paired.py" huawei40-duo-gate.zip paired.csv >paired.log 2>&1 || { tail -30 paired.log;exit 1; };tail -18 paired.log
for part in refs gate; do
    C=$secondary
    args=(--solver fgd=huawei40-duo-fgd.zip --solver duo=huawei40-duo.zip --solver v2)
    if [[ $part == gate ]]; then
        C=$primary
        args=(--solver gate=huawei40-duo-gate.zip)
    fi
    runset() {
        tag=$1
        shift
        taskset -c "$C" python3 -B "$@" "${args[@]}" --out "$tag-$part.csv" >"$tag-$part.log" 2>&1 || { tail -25 "$tag-$part.log"; exit 1; }
        wc -l "$tag-$part.csv"
    }
    runset previous "$D/duo/unseen.py"
    runset validation "$F/fresh.py" --offset 0
    runset new "$F/fresh.py" --offset 200000
    runset oldhold "$F/fresh.py" --offset 400000
    runset holdout "$F/fresh.py" --offset 600000
    runset stress "$D/duo/stress.py" --repeat 3
done
python3 -B - <<'PY'
import csv
for name in 'previous validation new oldhold holdout stress'.split():
    with open(name+'-refs.csv', newline='') as a, open(name+'-gate.csv',newline='') as b:
        left,right=csv.reader(a),csv.reader(b)
        fields=next(left)
        assert fields==next(right)
        with open(name+'.csv','x',newline='') as out:
            w=csv.writer(out,lineterminator='\n')
            w.writerow(fields)
            w.writerows(left)
            w.writerows(right)
PY
set -- no-p4 no-p5 no-both always-p4 always-p5 no-rescue
for mode in "$@";do
    C=$secondary
    if [[ $mode == always-p5 || $mode == no-rescue ]]; then C=$primary; fi
    case "$mode" in
       no-p4) opt=-DGATE_FOUR=0;;
       no-p5) opt=-DGATE_FIVE=0;;
       no-both) opt="-DGATE_FOUR=0 -DGATE_FIVE=0";;
       always-p4) opt=-DGATE_FOUR=2;;
       always-p5) opt=-DGATE_FIVE=2;;
       no-rescue) opt=-DGATE_NO_RESCUE;;
       *) exit 2;;
    esac
    trial=(python3 -B "$B/compare.py" --mode "$mode" --solution huawei40-duo-gate.zip
           --suite all --flags="$opt")
    taskset -c "$C" "${trial[@]}" --output "$mode.csv"
    if [[ $mode == no-p5 ]]; then C=$primary; fi
    taskset -c "$C" "${trial[@]}" --runs 3 --only "$weak" --output "weak-$mode.csv"
done
C=$secondary
taskset -c "$C" python3 -B "$F/paired.py" huawei40-duo-gate.zip activation.csv --trace >activation.log 2>&1 || { tail -30 activation.log;exit 1; };tail -18 activation.log
PYTHONPATH="$B" python3 -B - <<'PY'
from native import prepare
from pathlib import Path
for mode,path in [('gate','huawei40-duo-gate.zip'),('duo','huawei40-duo.zip'),('fgd','huawei40-duo-fgd.zip'),('v2',None)]:
    programs=prepare(mode,Path(path) if path else None)
    Path(mode).symlink_to(programs[mode][0])
Path('judge').symlink_to(programs['judge'][0])
PY
special="$D/fusion/special/special.py"
common=(--judge "$PWD/judge" --contest "$D" --solver "gate=$PWD/gate" --lock "$HW40_CACHE/timing.lock")
others=(--solver "fgd=$PWD/fgd" --solver "duo=$PWD/duo" --solver "v2=$PWD/v2")
taskset -c "$C" python3 -B "$special" "${common[@]}" "${others[@]}" --suite ABCDEFX --out edge.csv > edge.log || { tail edge.log; exit 1; }
tail -2 edge.log
taskset -c "$C" python3 -B "$F/same_run.py" huawei40-duo-gate.zip stages.csv
python3 -B "$special" "${common[@]}" "${others[@]}" --suite I --timeout 60 --out idle.csv
python3 -B "$special" "${common[@]}" --suite I --single-cpu --timeout 60 --repeats 3 --out pin.csv
python3 -B "$B/summarize.py" {gate,fgd,duo,v2}{,-repeat}.csv --mode gate --versus fgd,duo,v2 --prefix final
python3 -B "$B/summarize.py" hot-{gate,fgd,duo,v2}.csv --mode gate --versus fgd,duo,v2 --prefix hot
python3 -B "$B/summarize.py" weak-{gate,fgd,duo,v2}.csv --mode gate --versus fgd,duo,v2 --prefix weak
for group in previous validation new oldhold holdout; do
    python3 -B "$B/summarize.py" "$group.csv" --mode gate --versus fgd,duo,v2 --prefix "$group"
done
python3 -B "$B/summarize.py" gate.csv no-p4.csv no-p5.csv no-both.csv always-p4.csv always-p5.csv no-rescue.csv --mode gate --versus no-p4,no-p5,no-both,always-p4,always-p5,no-rescue --prefix ablation
python3 -B "$B/summarize.py" weak-{gate,no-p4,no-p5,no-both,always-p4,always-p5,no-rescue}.csv --mode gate --versus no-p4,no-p5,no-both,always-p4,always-p5,no-rescue --prefix weak-ablation
python3 -B "$F/package.py" --keep-p5 .
python3 -B "$D/fgd/check_invariants.py" --duo huawei40-duo.zip --fgd huawei40-duo-gate5.zip --behavior
python3 -B - <<'PY'
from pathlib import Path
from zipfile import ZipFile
for name in ('gate','gate5'):
 with ZipFile('huawei40-duo-'+name+'.zip') as z:
  assert z.namelist()==['Solution.cpp']
  Path(name+'.cpp').write_bytes(z.read('Solution.cpp'))
PY
${CXX:-g++} ${CXXFLAGS:-} -std=c++17 -O2 -DGATE_FIVE=2 -x c++ - <gate.cpp -o flag-version
${CXX:-g++} ${CXXFLAGS:-} -std=c++17 -O2 -x c++ - <gate5.cpp -o zip-version
cmp flag-version zip-version && echo 'binaries identical'
${CXX:-g++} ${CXXFLAGS:-} -std=c++17 -O2 -DGATE_FIVE=2 "$F/test_gate.cpp" -o test-gate5
./test-gate5
echo gate5-tests-ok
C=$primary
for mode in gate5; do
 opts=(--mode "$mode")
 opts+=(--solution huawei40-duo-gate5.zip)

 taskset -c "$C" python3 -B "$B/compare.py" "${opts[@]}" --suite all --output "$mode.csv" >"$mode.log" 2>&1 || { tail "$mode.log";exit 1; }
 taskset -c "$C" python3 -B "$B/compare.py" "${opts[@]}" --suite repeat --runs 2 --output "$mode-repeat.csv" >>"$mode.log" 2>&1
 taskset -c "$C" python3 -B "$B/compare.py" "${opts[@]}" --suite all --runs 3 --only 'extra-(02|06|10)|train-hot|test-hot|test-broad|holdout-05|train-short|memory-02|small-(08|10)' --output "hot-$mode.csv" >>"$mode.log" 2>&1
 taskset -c "$C" python3 -B "$B/compare.py" "${opts[@]}" --suite all --runs 3 --only "$weak" --output "weak-$mode.csv" >>"$mode.log" 2>&1
 wc -l "weak-$mode.csv" "$mode.csv" "$mode-repeat.csv" "hot-$mode.csv"
done
C=$secondary
part=gate5
args=(--solver gate5=huawei40-duo-gate5.zip)
runset previous "$D/duo/unseen.py"
runset validation "$F/fresh.py" --offset 0
runset new "$F/fresh.py" --offset 200000
runset oldhold "$F/fresh.py" --offset 400000
runset holdout "$F/fresh.py" --offset 600000
runset stress "$D/duo/stress.py" --repeat 3
PYTHONPATH="$B" python3 -B - <<'PY'
from native import prepare
from pathlib import Path
programs=prepare("gate5",Path("huawei40-duo-gate5.zip"))
Path("gate5").symlink_to(programs["gate5"][0])
PY
special="$D/fusion/special/special.py"
common=(--judge "$PWD/judge" --contest "$D" --solver "gate5=$PWD/gate5" --lock "$HW40_CACHE/timing.lock")
taskset -c "$C" python3 -B "$special" "${common[@]}" --suite ABCDEFX --out edge-gate5.csv >edge-gate5.log 2>&1 || { tail -10 edge-gate5.log;exit 1; }
tail -1 edge-gate5.log
python3 -B "$special" "${common[@]}" --suite I --timeout 60 --out idle-gate5.csv
python3 -B "$special" "${common[@]}" --suite I --single-cpu --timeout 60 --repeats 3 --out pin-gate5.csv
python3 -B "$F/report.py" "$PWD"
