# Reproducing the scheduling study

This supplement covers three distinct checks. Section 1 reconstructs the paper tables from the recorded measurements, without compiling anything. Section 2 checks the input inventory and the C++ implementation. Section 3 measures the same workloads again on another host. Sections 4–6 explain what the checks establish and how to trace a result to its original records.

## 1. Verify the archived evidence offline

Use the repository revision containing this supplement, with its original directory structure. Run commands from the repository root. Keep the original bytes of the source JSON files and compressed streams. The following revisions serve different purposes.

| Revision | What it identifies |
|---|---|
| [716c5ba](https://github.com/ajsjsjjbshshsj/HCDS/commit/716c5ba941107c9886048c9263eecb3ca48670ca) | Algorithm baseline inherited from the development study. This is the `base` field in the lock. |
| [a4a68a6](https://github.com/ajsjsjjbshshsj/HCDS/commit/a4a68a6cc37f84d58db0ee16edad1eeef9b2c813) | Pre-run freeze of sources, design, exclusions, inputs and protocol. The `commit` field of both run manifests refers to this revision. |
| [601725e](https://github.com/ajsjsjjbshshsj/HCDS/commit/601725e86654b23feee9768e578b9cd023c0d700) | Step 8.7 archive containing the measurements and the subsequent per-case audit correction. |
| This paper revision | Adds the paper tables, figure sources and checks. It retains the frozen scheduling code and the historical records. |

Use Python 3.10 or later. Here `python` denotes the interpreter in the active environment. The numerical audit uses the standard library. The source files are listed in [frozen.json](../../examples/step87/frozen.json). The run manifests for [MSVC](../../examples/step87/msvc/run.json) and [GCC](../../examples/step87/gcc/run.json) identify the environment, binary checksum, process IDs, lock digest and raw artifact checksums.

```sh
python -B examples/workflows87.py
python -B examples/paper88_data.py --check
python -B examples/paper88.py --check
```

The first command rebuilds seven trace conversions in memory. The second [checks both archives](../../examples/paper88_data.py) against the frozen sources, reconstructs the historical summaries, runs an independent statistical check and verifies the corrected opportunity counts. It checks agreement of deterministic evidence across builds and compares the derived rows and column order with the [paper tables](data/). Expected file sizes in data rows are 8 for `main.csv`, 216 for `contrasts.csv`, 7 each for `workload.csv` and `gates.csv`, and 24 for `regressions.csv`. The last table includes each selected worst case on **both** builds. Count distinct witnesses before interpreting the number of failures.

The third command checks the generated plot data, LaTeX inputs, citation order and figure fingerprints. It does not typeset the article. The [paper README](README.md) covers the extra dependencies for regenerating figures and compiling the manuscript.

To isolate a failing stage, run these component checks. The independent checker also runs inside `verify`. It recomputes every paired point and the confirmatory intervals using a separate implementation.

```sh
python -B examples/step87.py verify examples/step87/msvc --sources
python -B examples/step87.py verify examples/step87/gcc --sources
python -B examples/independent87.py examples/step87/msvc
python -B examples/independent87.py examples/step87/gcc
python -B examples/holdout_opportunities.py examples/step87/msvc
python -B examples/holdout_opportunities.py examples/step87/gcc
```

Expect 184 configurations, 3,312 case–contrast pairs, 108 stratum–contrast rows and zero excluded comparisons per build. The opportunity check reports 717 first-stage misses per build.

## 2. Build and check inputs on a new host

Use a C++17 toolchain, CMake, Ninja and Python. A recent CMake with `ctest --test-dir` is convenient. Use an MSVC developer terminal on Windows or a GCC shell on Linux. Run the two builds separately. The driver reads the single-configuration Release cache and expects the executables in the build root. Keep the default floating-point rules, including round-to-nearest and gradual underflow. Reassociation or fast-math options invalidate the numerical argument in the [proof notes](proof_notes.md).

The commands below use a fresh directory named `build-repro`. Give each toolchain its own directory. Only the final Python test command needs pytest.

```sh
cmake -S . -B build-repro -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-repro --parallel 4
ctest --test-dir build-repro -C Release --output-on-failure -R "^(window_scan|step84_audit|step84_records|step85_gate|step87_smoke|step87_replay)$"
build-repro/step87_experiment examples/step87/public build-repro/catalog catalog
python -B examples/freeze87.py build-repro build-repro/catalog
python -B -m pytest -p no:cacheprovider -q examples/test_freeze87.py examples/test_workflows87.py examples/test_replay87.py examples/test_statistics87.py examples/test_independent87.py
```

On Windows the executable is `build-repro/step87_experiment.exe`. The small C++ tests exercise ties, overload and numerical boundaries, switches, audit checks and replay. The smoke test uses three development inputs. The `catalog` command serializes the holdout without scheduling it. [freeze87.py](../../examples/freeze87.py) also runs `step6_inputs` to regenerate historical digests. Expect 1,384 historical rows, 65 new groups and 184 variants, with the existing lock confirmed. Leave the lock and the development calibration unchanged.

### Input inventory

The [manifest](../../examples/step87/manifest.csv) identifies each weighted DAG and its network variants. The [exclusion list](../../examples/step87/history.csv) covers 1,285 earlier rows and 99 development configurations. The checker compares numbered edge sets and task counts, requires one weighted DAG per base group and checks each full input for duplicates. Vertex renumbering can hide isomorphic graphs.

| Stratum | Base DAGs | Configurations | Source or selection |
|---|---:|---:|---|
| primary | 40 | 120 | Seeds 870100–870139, 100 tasks, direct, last and middle |
| target | 20 | 40 | Subset of primary, constructed fan-in ≥ 16, last or middle |
| small | 12 | 24 | Seeds 870200–870211, 50 tasks, direct and middle |
| large | 6 | 12 | Seeds 870300–870305, 500 tasks, direct and middle |
| montage | 4 | 16 | One execution for each of four input scales |
| seismology | 3 | 12 | One execution for each of three input scales |

Exclude the nested target row when counting totals. [step87_cases.h](../../examples/step87_cases.h) fixes the groups. [step86_cases.h](../../examples/step86_cases.h) defines the generators and networks. Eight single-slot processors repeat speeds of 500, 1,000, 1,000 and 2,000 MI/s, each with 100,000 decimal MB. The three zero-latency route layouts use one hop at B, two at 2B, or three at 4B, 4B and 2B, respectively. B is 16,777,216 bytes/s at baseline. Each public DAG also has a fourth variant, `middle5`, scaling all link bandwidths to target CCR 5. The numerator averages unqueued route costs over distinct ordered processor pairs and then over all DAG edges, counting zero-byte dependencies. The denominator averages task durations over processors and tasks. The fourth variant changes bandwidth while holding compute work and edge bytes fixed.

### Seven public source records

The [public manifest](../../examples/step87/public/manifest.csv) lists file URLs, SHA-256 digests, per-record conversion totals and the task counts below. [WfInstances](https://github.com/wfcommons/WfInstances) supplied Pegasus executions on Chameleon at revision `9a553f86520289f865b9d35fc64d497a414524c6`. The archive includes the [original JSON files and license notices](../../examples/step87/public/upstream/). Credit the [WfInstances dataset](https://doi.org/10.5281/zenodo.12510982) and the [WfCommons framework](https://doi.org/10.1016/j.future.2021.09.043) when reusing these records.

| Local ID | Original filename | Tasks | Dependencies |
|---|---|---:|---:|
| montage_2mass01 | montage-chameleon-2mass-01d-001.json | 103 | 231 |
| montage_2mass015 | montage-chameleon-2mass-015d-001.json | 310 | 798 |
| montage_dss075 | montage-chameleon-dss-075d-001.json | 178 | 444 |
| montage_dss10 | montage-chameleon-dss-10d-001.json | 472 | 1,284 |
| seismology_300p | seismology-chameleon-300p-001.json | 301 | 300 |
| seismology_400p | seismology-chameleon-400p-001.json | 401 | 400 |
| seismology_500p | seismology-chameleon-500p-001.json | 501 | 500 |

[workflows87.py](../../examples/workflows87.py) uses the [development converter](../../examples/workflows86.py) and checks disjointness against four earlier trace records. It indexes tasks in declaration order, multiplies recorded seconds by 1,000 MI/s and sums shared output/input bytes per producer–consumer dependency. Control dependencies retain zero bytes. External inputs with no internal producer add no transfer. Missing memory is set to 1 MB for 1,675 of 2,266 tasks. The study measures simulated DAGs derived from traces. Its results cannot establish execution speed or memory pressure on the original machines.

## 3. Remeasure the frozen design

Use a full Git checkout that contains the freeze commit. Source-only snapshots can run the archive checks in Section 1. The fresh-run driver also reads the committed lock with Git. Run from the paper checkout after Section 2. The output directory `build-repro/repeat` must be absent. Keep the host otherwise idle. Avoid concurrent builds or tests during timing.

```sh
python -B examples/step87.py run build-repro build-repro/repeat a4a68a6cc37f84d58db0ee16edad1eeef9b2c813
python -B examples/step87.py verify build-repro/repeat/data --sources
```

The [driver](../../examples/step87.py) checks the committed lock, source files and executable, runs catalog and audit, and then launches timing processes 1 and 2 sequentially. It retains `raw/`, checksummed `data/` and reconstructed `summary/`. Keep failed attempts and any `raw/failure.txt` for diagnosis. Changes to host timings are expected. A new measurement of this inventory cannot serve as a new independent holdout.

**Audit correction.** The locked summarizer reads an absent counter key when writing the per-case `missed` field of `outcomes.csv`. Its zero default is invalid. Preserve that historical table for exact verification. Use [opportunities.csv](../../examples/step87/msvc/opportunities.csv) for corrected per-case counts. The [correction](../../examples/holdout_opportunities.py) reconstructs the counts from raw position flags, checks the differences in completed trials and reconciles them with all six strata in `gates.csv`. The correction leaves timings, plans, grouped gate counts and intervals unchanged.

The correction script reads raw files and summary CSVs from one directory. For a fresh run, execute the following Python snippet from the repository root in a Python interpreter to create a separate audit directory. It copies the four input tables and one compressed position stream required by the script.

```python
from pathlib import Path
from shutil import copy2

base = Path("build-repro/repeat")
audit = base / "opportunity-check"
audit.mkdir()
for name in ("inputs.csv", "audit.csv", "positions.csv.gz"):
    copy2(base / "data" / name, audit)
for name in ("outcomes.csv", "gates.csv"):
    copy2(base / "summary" / name, audit)
```

Return to the shell and run the following commands. The first creates a new file and refuses to overwrite one.

```sh
python -B examples/holdout_opportunities.py build-repro/repeat/opportunity-check --write
python -B examples/holdout_opportunities.py build-repro/repeat/opportunity-check
```

## 4. Map algorithms and raw records to the paper

[Full](../../cpp/src/tca_heft_scheduler.cpp) visits processors by ID. All screening arms visit by unqueued finish bound and ID. Only a complete trial can update the incumbent. Each processor candidate sees the committed prefix and its own temporary reservations. Only the winning trial commits. The [screening pass](../../cpp/src/sp_tca_heft_scheduler.cpp) and [window scanner](../../cpp/src/window_scan.h) implement the filters. The [study harness](../../examples/step86_study.h) assigns the method names. Timing tables append `.light.cache` to these names.

| Method IDs | Role |
|---|---|
| full, lower, capacity | Exhaustive equivalence reference, unqueued lower bound, and preselected strong fixed baseline with one loose envelope per link |
| slot, tight, packed, fast | Loose then slot-tightened envelope, directly tightened envelope, same check with hop collection, and the latter plus subwindow checks |
| single, multi, relax | Gated tight envelope, gated envelope plus optional subwindows, and single with minimum support reduced from 32 to 1 |
| pressure, predict, shadow | Pressure-based activation, prediction-only activation, and the multi checks with all eliminations suppressed |

The [frozen masks](../../cpp/src/adaptive_model.h) select the same bins for predict and multi. No second-stage bin is active. Multi still prepares hop buckets. The 717 first-stage misses are separate from the 688 additional opportunities found by fast over tight. Of those 688, the first gate prevented 72 from reaching the second, and the second gate skipped 616. The second-stage denominator must respect which candidates reached it.

| Archived evidence within each build | Interpretation and checks |
|---|---|
| `design.csv`, `dag.txt.gz`, `inputs.csv`, `rejected.csv` | Design, serialized weighted inputs with insertion order, workload metrics and rejection log |
| `replay.txt.gz` | Full trials, commitments, final slot order and independently simulated execution. [Replay checker](../../examples/check_replay87.py) checks these against the DAG. The simulator receives mapping and slot order only. |
| `audit.csv`, `positions.csv.gz` | Core nine methods and per-position evidence, including actual EFT, the incumbent at each visit, and exclusion flags |
| `controls.csv`, `positions_slot.csv.gz`, `positions_controls.csv.gz` | Extra four controls, slot audit, and pressure, predict and shadow decisions |
| `work.csv`, `gains.csv`, `gates.csv`, `opportunities.csv` | Work counts, paired differences in elimination sets, conditional denominators and corrected case counts. These feed [workload.csv](data/workload.csv) and [gates.csv](data/gates.csv) alongside the raw audit. |
| `clock1.csv`, `clock2.csv`, `timings1.csv.gz`, `timings2.csv.gz` | Clock resolution and individual pairs. [Case and group statistics](../../examples/statistics87.py) feed [contrasts.csv](data/contrasts.csv), [main.csv](data/main.csv) and [regressions.csv](data/regressions.csv). |

Across 28,264 task prefixes and 226,112 feasible positions per build, compare the selected processor, planned times, compute and link reservations, final slot order and replay with Full. Candidate visits and the number of discarded trials may differ. To reproduce the incremental count, sum `evaluated` in `audit.csv` once per configuration, first for tight and then for fast. The difference is 55,518 − 54,830 = 688. The respective calendar query counts are 106,478 and 409,084. The `windows` counter mixes distinct suffix releases, tree deadline batches and enumerated fallback windows.

## 5. Recover the timing estimand

The [experiment driver](../../examples/step87_experiment.cpp) fixes 18 ordered contrasts. Each timing process uses its own seed, 8706101 or 8706102, to shuffle configurations, contrasts and five AB plus five BA rounds per pair. For each configuration and contrast, each process runs one warm-up pair in reverse of the first recorded order. Each build therefore has 184 × 18 × 20 = 66,240 measured pairs. The left method remains A even when it runs second.

T measures the host-side schedule call in nanoseconds with a fresh per-call route cache and lightweight output. It includes ranking, feature extraction, decisions, checks, trials, temporary storage and result construction. Input conversion, the static communication cost matrix, detailed audit, replay, file I/O and destruction of the returned object lie outside the interval. Use the paired clocks to compare T. The audit's internal component timers include instrumentation. M is the separate simulated makespan in seconds.

For each configuration and contrast, divide the median of the 20 A times by the median of the same 20 B times. Call the ratio R. The saving D is the first median minus the second. R > 1 favors B. Recompute within AB, BA and each process for sensitivity. Across configurations report the median R. The smallest R identifies the worst relative loss, with slowdown 1/R − 1 when R < 1. The maximum of max(0, −D) identifies the worst absolute loss. These IDs can differ. If any endpoint falls below that process's observed minimum positive clock increment, the entire case–contrast is marked missing and affected intervals are withheld. Keep all raw rows.

## 6. Reconstruct intervals and interpret the limits

The [frozen statistical protocol](../step87_statistics.md) uses 20,000 paired bootstrap draws. Within each stratum, sort base group names and resample as many groups as observed with replacement, retaining all variants and multiplicities. Take the median of configuration ratios in each draw. Use Python's `random.Random` with seeds 8707001 through 8707006 for primary, target, small, montage, seismology and large, respectively. Use linear interpolation at zero-based index (n − 1)p for quantiles. Both builds and all contrasts use the same group draws within a stratum. Never pool build times.

The four prespecified comparisons are primary tight/fast and capacity/multi, and target lower/fast and lower/multi. Both builds together give eight tests. Report nominal 95% percentile intervals and, for these eight tests, 99.375% Bonferroni intervals with tails at 0.003125 and 0.996875. The frozen speed criterion requires an adjusted lower endpoint above 1, full equivalence, complete measurements and a small-graph median R ≥ 1/1.05 and minimum R ≥ 1/1.20 for that method pair. Only target lower/multi on MSVC passes. This gives no cross-build claim of consistent acceleration.

The two environments ran sequentially on one Intel Core i9-14900HX, with Windows MSVC 19.44 /O2 and WSL2 GCC 15.2 -O3. Compiler, operating system and runtime effects are confounded. The intervals describe variation across the sampled graphs and preserve dependence among variants. They do not model all timing noise. Four Montage records and three seismic records offer limited coverage of two previously studied families. Additional scans can certify more eliminations while increasing planning time. These experiments assess the overhead of preserving one deterministic scheduler's decisions in a simulator.
