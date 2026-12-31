"""Rebuild the window study tables from the verified results available for each host."""
import argparse
import csv
import json
from pathlib import Path
from statistics import median

from stats_ext import MAIN, _design


BASE = Path(__file__).resolve().parent
REPORT = BASE.parents[1] / "docs" / "window_tables.md"
HOSTS = {"msvc": "本机 MSVC", "arm": "GitHub Actions ARM", "gcc": "本机 GCC"}
PAIRS = (("full", "capacity"), ("tight", "fast"), *MAIN,
         ("compact", "select"), ("tight", "select"))
METHODS = ("full", "capacity", "tight", "fast", "compact", "select")


def read(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def indexed(path, fields, expected):
    rows = read(path)
    index = {tuple(r[key] for key in fields): r for r in rows}
    if len(index) != len(rows) or index.keys() != expected:
        raise ValueError(f"incomplete or duplicate records in {path}")
    return index


def number(x):
    return f"{float(x):.4f}" if x not in (None, "") else "—"


def interval(row, name="ci"):
    lo, hi = row[name+"_low"], row[name+"_high"]
    return f"[{number(lo)}, {number(hi)}]" if lo and hi else "—"


def table(out, headers, body):
    out.append("| " + " | ".join(headers) + " |")
    out.append("|---" + "|---:" * (len(headers)-1) + "|")
    for row in body:
        out.append("| " + " | ".join(str(x) for x in row) + " |")
    out.append("")


def verify_work(work, names):
    for name in names:
        rows = [work[name, method] for method in METHODS]
        if len({float(r["makespan_s"]) for r in rows}) != 1:
            raise ValueError(f"replay difference for {name}")
        tight, fast, compact, select = rows[2:]
        for r in (fast, compact, select):
            if int(tight["evaluated"]) - int(r["evaluated"]) != int(r["subwindow"]):
                raise ValueError(f"inconsistent subwindow count for {name}")
        if fast["subwindow"] != compact["subwindow"] or int(select["subwindow"]) > int(fast["subwindow"]):
            raise ValueError(f"changed rejection set size for {name}")


def verify_pair(row, observations, confirmatory):
    ratios = [float(r["ratio"]) for r in observations]
    worst = min(observations, key=lambda r: (float(r["ratio"]), r["case"]))
    loss = min(observations, key=lambda r: (float(r["delta_ns"]), r["case"]))
    expected = dict(n=len(observations), n_bases=len({r["base"] for r in observations}),
                    better=sum(v > 1 for v in ratios), worse=sum(v < 1 for v in ratios),
                    equal=ratios.count(1), confirmatory=int(confirmatory))
    if (any(int(row[k]) != n for k, n in expected.items()) or
            float(row["median_ratio"]) != median(ratios) or
            row["worst_case"] != worst["case"] or float(row["worst_ratio"]) != min(ratios) or
            row["worst_loss_case"] != (loss["case"] if float(loss["delta_ns"]) < 0 else "") or
            float(row["worst_loss_ns"]) != max(0, -float(loss["delta_ns"]))):
        raise ValueError(f"inconsistent summary for {row['group']} {row['a']}/{row['b']}")
    if confirmatory:
        passed = bool(row["adjusted_low"]) and float(row["adjusted_low"]) > 1 and row["small_ok"] == "1"
        if int(row["passes"]) != int(passed):
            raise ValueError("inconsistent prespecified decision")
    elif row["passes"] or row["adjusted_low"] or row["adjusted_high"]:
        raise ValueError("exploratory results labeled as a test")


def load_host(directory, host, manifest, groups):
    run = json.loads((directory / "run.json").read_text(encoding="utf-8"))
    if run["host"] != host or not run["cpu"]:
        raise ValueError(f"wrong host or missing CPU in {directory}")
    names = [r["case"] for r in manifest]
    work = indexed(directory / "work.csv", ("case", "method"), {(n, m) for n in names for m in METHODS})
    verify_work(work, names)
    cases = indexed(directory / "cases.csv", ("case", "a", "b"), {(n, *p) for n in names for p in PAIRS})
    summary = indexed(directory / "summary.csv", ("group", "a", "b"),
                      {(g, *p) for g in groups for p in PAIRS})
    for r in manifest:
        if any(cases[r["case"], a, b]["base"] != r["group"] for a, b in PAIRS):
            raise ValueError("case mapped to wrong base graph")
    for (group, a, b), row in summary.items():
        verify_pair(row, [cases[n, a, b] for n in groups[group]],
                    host != "gcc" and group == "join" and (a, b) in MAIN)
    return " ".join(run["cpu"].split()).replace("|", r"\|"), work, cases, summary


def workload(group, names, work):
    def total(method, field):
        return sum(int(work[n, method][field]) for n in names)

    def series(field, methods):
        return " → ".join(f"{total(m, field):,}" for m in methods.split())

    added = total("fast", "subwindow")
    kept = total("select", "subwindow")
    return (group, series("evaluated", "full capacity tight"), added, kept, added-kept,
            series("windows", "fast compact select"), series("queries", "tight fast compact select"),
            series("trial_hops", "tight fast select"))


def contrast_rows(group, summary, cases):
    for a, b in PAIRS:
        r = summary[group, a, b]
        worst = cases[r["worst_case"], a, b]
        counts = "/".join(r[k] for k in ("better", "equal", "worse"))
        loss = r["worst_loss_case"]
        yield (f"{a}/{b}", number(r["median_ratio"]), interval(r), number(float(r["median_delta_ns"])/1000),
               counts, f"{r['order_flip']}/{r['process_flip']}",
               f"{number(worst['ratio'])} · `{worst['case']}`",
               f"{number(float(r['worst_loss_ns'])/1000)} · `{loss}`" if loss else "—")


def tables(base=BASE):
    manifest = read(base / "manifest.csv")
    bases, groups, _ = _design(manifest)
    layers = ["join", "join_p8", "join_p16", "join_p32", "small", "large", "public"]
    layers = [g for g in layers if g in groups] + sorted(groups.keys()-set(layers))
    inventory, hosts, main = [], {}, []
    for tag, title in HOSTS.items():
        directory = base / "results" / tag
        role = "探索" if tag == "gcc" else "正式"
        if not directory.exists():
            inventory.append((title, role, "—", "待归档"))
            continue
        cpu, work, cases, summary = load_host(directory, tag, manifest, groups)
        hosts[tag] = work, cases, summary
        inventory.append((title, role, cpu, f"[运行记录](../examples/extension/results/{tag}/run.json)"))
        for pair in MAIN:
            r = summary[("join",)+pair]
            verdict = {"0": "未通过", "1": "通过", "": "探索"}[r["passes"]]
            main.append((title, "/".join(pair), number(r["median_ratio"]), interval(r),
                         interval(r, "adjusted"), number(r["small_median"]), number(r["small_worst"]), verdict))
    if not hosts:
        raise ValueError("no archived hosts available")
    out = ["# Step 8.8a　多窗判别、成本与退化明细", "",
           "[统计协议](window_statistics.md) · [输入清单](../examples/extension/manifest.csv) · "
           "[生成脚本](../examples/extension/report_ext.py)", "",
           f"共 {len(set(bases.values()))} 个基础图、{len(bases)} 个配置，已归档 {len(hosts)}/{len(HOSTS)} 个环境。"
           "下表列出运行调度器的 CPU。后文的处理器数指离散事件模型中的计算节点。"
           "同一宿主机的不同构建不能增加独立硬件样本数。", ""]
    table(out, ("运行环境", "角色", "宿主机 CPU", "归档"), inventory)
    out.extend(["## join 主组的四项预定比较", "",
                "R 为各配置的 A 与 B 耗时中位数之比，再跨配置取中位数。大于 1 表示右侧 B 较快。"
                "每个区间按基础图有放回重抽 20,000 次。两套正式环境共八项检验，调整下限须严格大于 1，"
                "且同一对照在 small 的中位比至少为 1/1.05、最小比至少为 1/1.20。按未舍入值判定。"
                "探索副本只列名义区间。", ""])
    table(out, ("环境", "A/B", "R", "95% 区间", "99.375% 调整区间", "小图中位", "小图最小", "判定"), main)
    if "msvc" in hosts and "arm" in hosts:
        supported = ["/".join(pair) for pair in MAIN
                     if all(hosts[tag][2][("join",)+pair]["passes"] == "1" for tag in ("msvc", "arm"))]
        out.extend([f"两个正式环境均满足约束的配对共 {len(supported)} 项。"
                    + ("、".join(supported)+"。" if supported else ""), ""])
    else:
        out.extend(["正式环境尚未收齐，暂不判断跨环境结果。", ""])
    out.extend(["## 分层与模拟规模", "",
                "join 按模拟处理器数分解，public 按应用来源分解。子层和上层不可累加。", ""])
    info = {r["case"]: r for r in manifest}
    design = []
    for group in layers:
        names = groups[group]
        tasks = [int(info[n]["tasks"]) for n in names]
        processors = sorted({int(info[n]["processors"]) for n in names})
        design.append((group, len({bases[n] for n in names}), len(names), f"{min(tasks)}～{max(tasks)}",
                       "、".join(map(str, processors)), "、".join(sorted({info[n]["topology"] for n in names}))))
    table(out, ("层", "基础组", "配置", "任务数", "模拟处理器", "拓扑"), design)
    out.extend(["## 读表约定", "",
                "每个环境先列工作量。新增为 fast 相对 tight 额外排除的位置数，compact 在相同位置给出相同判败。"
                "select 的保留与漏过分别计实际获得和放弃的额外排除机会。"
                "扫描数是工作计数，不同路径可能一次覆盖多个端点窗。日历查询和试排跳数的单次成本不同。"
                "试排跳数中 fast 与 compact 相同，故只列 fast。", "",
                "各层的八组直接配对给出名义 95% 区间。Δ 为逐例 A 减 B 的纳秒差再取中位数，换算成微秒。"
                "快、平、慢按 B 计配置数，翻转依次报告 AB 与 BA、两进程分别落在 1 两侧的配置数。"
                "最小 R 和最大绝对多耗各自选例，并列取编号最小的配置。最小 R 可大于 1，无损失则多耗栏留横线。"
                "各层的最差实例可回查逐例表的两端时长、顺序和进程比值。", ""])
    for tag, (work, cases, summary) in hosts.items():
        root = f"../examples/extension/results/{tag}"
        out.extend([f"## {HOSTS[tag]}", "", f"[工作量]({root}/work.csv) · [逐例]({root}/cases.csv) · "
                    f"[全部统计量]({root}/summary.csv)", ""])
        table(out, ("层", "试排 full → capacity → tight", "新增", "保留", "漏过",
                    "扫描 fast → compact → select", "查询 tight → fast → compact → select",
                    "试排跳 tight → fast → select"),
              [workload(group, groups[group], work) for group in layers])
        for group in layers:
            out.extend([f"### {HOSTS[tag]} · {group}", ""])
            table(out, ("A/B", "R", "95% 区间", "Δ μs", "快/平/慢", "翻转", "最小 R · 配置", "最大多耗 μs · 配置"),
                  contrast_rows(group, summary, cases))
    return "\n".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = tables()
    if args.check:
        if REPORT.read_text(encoding="utf-8") != text:
            raise ValueError("window tables differ from archived measurements")
        print("verified window tables and worst cases")
    else:
        REPORT.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
