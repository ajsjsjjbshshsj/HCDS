"""Render human-readable contrasts and worst cases from the verified Step 8.7 archives."""
import argparse
import csv
from pathlib import Path

from statistics87 import strata

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "examples/step87"
REPORT = ROOT / "docs/step87_tables.md"
SECTIONS = dict(primary="合成主组",target="高入度共享子组",small="小图",large="大图",
                montage="Montage",seismology="地震工作流")


def read(tag, name):
    with (BASE / tag / (name+".csv")).open(encoding="ascii",newline="") as f:
        return list(csv.DictReader(f))


def interval(r, prefix="ci"):
    if not r[prefix+"_low"]:
        return "缺失"
    return f"[{float(r[prefix+'_low']):.3f}, {float(r[prefix+'_high']):.3f}]"


def tables():
    out = ["# Step 8.7 分层计时与退化明细", "",
           "[结论](step87_results.md) · [协议](step87_protocol.md) · [统计口径](step87_statistics.md) · "
           "[生成脚本](../examples/report_holdout.py) · [MSVC](../examples/step87/msvc/) · [GCC](../examples/step87/gcc/)", "",
           "每行直接配对。R 为 T(左)/T(右)，大于 1 表示右方较快。Δ 是左减右的配对差值中位数，单位 μs。"
           "快、平、慢按右方计。顺序和进程列分别为 AB 与 BA、第一与第二进程的中位比。"
           "星号表示主检验，同时给 99.375% 调整区间。未标星只作探索。目标组包含在主组内。", "",
           "表中最差比例按最小 R 选取，即使所有配置均改善也保留。最大损失按右方超过左方的最大时间选取，"
           "单位 μs。无损失时留横线。实际配置可凭编号在 [输入清单](../examples/step87/manifest.csv) 查找。"]
    for tag in ("msvc","gcc"):
        groups = read(tag,"groups")
        inputs = {r["case"]:r for r in read(tag,"inputs")}
        layers = strata(inputs)
        for key,title in SECTIONS.items():
            ids = layers[key]
            block = [r for r in groups if r["group"] == key]
            if len(block) != 18 or any(int(r["n"])+int(r["missing"]) != len(ids) for r in block):
                raise ValueError("incomplete contrast table")
            out.extend(["", f"## {tag.upper()} · {title}", "",
                        f"{len(set(inputs[i]['group'] for i in ids))} 个基础图，{len(ids)} 个配置。", "",
                        "| 左 / 右 | R | Q1～Q3 | 95% 区间 | 调整区间 | Δ μs | 快/平/慢 | 缺 | AB / BA | 进程 1 / 2 |",
                        "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|"])
            worst = ["", "| 左 / 右 | 最小 R | 对应配置 | 最大损失 μs | 对应配置 |",
                     "|---|---:|---|---:|---|"]
            for r in sorted(block,key=lambda t: (-int(t["confirmatory"]),t["a"],t["b"])):
                name = r["a"].split(".")[0]+" / "+r["b"].split(".")[0]
                if r["confirmatory"] == "1":
                    name += " ★"

                def fmt(k, s=1, p=3):
                    return f"{float(r[k])/s:.{p}f}" if r[k] else "—"

                adj = interval(r,"adjusted") if r["confirmatory"] == "1" else "—"
                counts = "/".join(r[k] for k in ("better","equal","worse"))
                out.append(f"| {name} | {fmt('median_ratio')} | {fmt('ratio_q1')}～{fmt('ratio_q3')} | "
                           f"{interval(r)} | {adj} | {fmt('median_delta_ns',1000,1)} | {counts} | "
                           f"{r['missing']} | {fmt('median_ab')} / {fmt('median_ba')} | "
                           f"{fmt('median_p1')} / {fmt('median_p2')} |")
                worst.append(f"| {name} | {fmt('worst_ratio')} | {r['worst_case'] or '—'} | "
                             f"{fmt('worst_loss_ns',1000,1)} | {r['worst_loss_case'] or '—'} |")
            out.extend(worst)
    return "\n".join(out)+"\n"


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--check",action="store_true")
    if ap.parse_args().check:
        if REPORT.read_text(encoding="utf-8") != tables():
            raise ValueError("Step 8.7 table drift")
        print("verified 216 grouped contrasts and worst cases")
    else:
        REPORT.write_text(tables(),encoding="utf-8",newline="\n")
