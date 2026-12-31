# Supplementary data dictionary

The manuscript concerns planning time for one deterministic scheduler. The two builds used the same data on one host. Read reproduction.md for the original records, checks, source revisions and exact grouping rules. All seven CSV files are UTF-8 text with a header. Empty fields indicate inapplicable statistics. A suffix of _ns means host nanoseconds. The example uses simulated seconds.

| File | Rows | Key and interpretation |
|---|---:|---|
| data/witness.csv | 6 | Figure 1. One row per example and final-link input. Release is the optimistic start bound. Start and end are the reference trial intervals, including the insertion of A before B and C. Deadline is the exact-arithmetic bound. These development examples are excluded from inference. |
| data/workload.csv | 7 | Table 1. One row per stratum plus a deduplicated total. Counts of completed trials are named for the method. Added and lost compare the two rejection sets at the same positions. The scan counter includes grouped root reads. Prefixes, feasible positions and ties have separate denominators. |
| data/main.csv | 8 | Table 2 and Figure 2. Build, stratum and ordered method pair define a row. Median ratio above one favors B. Better/equal/worse count configurations for B. Reported intervals are nominal 95% and adjusted 99.375%. Small-graph constraints use the same method pair. |
| data/contrasts.csv | 216 | Table 3 and all planned or descriptive strata, 18 pairs by 6 strata by 2 builds. Includes the eight main rows. AB and BA refer to timing order. P1 and P2 identify the two processes. Quartiles are across configurations. Only prespecified comparisons have an adjusted interval and a pass decision. |
| data/cases.csv | 240 | Figure 3. Per-build primary tight/fast ratios from paired medians and additional exclusions. No jitter or screening. The two builds and the networks of one base are dependent observations. |
| data/gates.csv | 7 | Reach, activation, first-gate hits, corrected misses and unsupported bins. Before-gate and reached misses refer to second-stage opportunities. Denominators differ by stage. |
| data/regressions.csv | 24 | Union of worst relative and absolute cases for the prespecified pairs, with the corresponding case on the other build. Negative delta means B took longer. Flags indicate the worst case on that particular build. |

The target stratum is nested in primary. The two public strata are Montage and Seismic Cross Correlation. Repeating a network or pairing a build never creates a new independent base. The immutable [raw archive](https://github.com/ajsjsjjbshshsj/HCDS/tree/601725e86654b23feee9768e578b9cd023c0d700/examples/step87) includes third-party notices and the original historical summary. Use the corrected per-case opportunities when analyzing missed rejections. No extra timing rounds were gathered for this paper.
