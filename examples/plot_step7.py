"""Render thesis exhibits from rebuilt evidence and the five original timing repetitions."""
import argparse
import csv
from pathlib import Path
from statistics import median, quantiles

ROOT = Path(__file__).resolve().parent
RAW = ROOT / "step6" / "holdout"
INK, GRAY, TEAL, BLUE, RUST = "#19344C", "#5B6D80", "#00796F", "#245D96", "#AC461C"
SERIES = (("msvc", "MSVC", BLUE, "o"), ("gcc", "GCC", TEAL, "D"))


def rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def paired():
    """The same filtering is applied to both builds, before looking at timings."""
    added = {r["case"]: int(r["slot"]) for r in rows(RAW / "pruning.csv")
             if r["mode"] == "slot" and r["case"].startswith(("A_", "B_"))}
    if len(added) != 800 or sum(added.values()) != 123:
        raise ValueError("Unexpected primary pruning cohort")
    result = {}
    for platform, *_ in SERIES:
        timing = {}
        for row in rows(RAW / ("timings.csv" if platform == "msvc" else "timings_gcc.csv")):
            key = row["case"], row["mode"]
            samples = [int(row[f"t{i}_ns"]) for i in range(1, 6)]
            duration = median(samples)
            if key in timing or min(samples) < 0 or duration <= 0 or duration != int(row["median_ns"]):
                raise ValueError(f"Invalid timing for {key}")
            timing[key] = duration
        for selection, baseline, mode in [
            ("A", "full", "slot"), ("B", "full", "slot"), ("C", "full", "slot"),
            ("extra", "capacity", "slot"), ("same", "capacity", "slot")
        ]:
            if selection in ("A", "B", "C"):
                cases = [c for c, m in timing if c.startswith(selection + "_") and m == baseline]
            else:
                cases = [c for c in added if bool(added[c]) == (selection == "extra")]
            ratio = [timing[c, baseline] / timing[c, mode] for c in cases]
            result[platform, selection] = (len(cases), *quantiles(ratio, n=4, method="inclusive"))
    return result


def finish(fig, path, plt):
    fig.savefig(path, dpi=220, facecolor="white")
    plt.close(fig)


def performance(output, plt):
    data = paired()
    fig, panels = plt.subplots(1, 2, figsize=(8.2, 3.42))
    fig.subplots_adjust(left=.119, right=.966, bottom=.235, top=.765, wspace=.51)
    for ax, title, subtitle, groups, ticks in [
        (panels[0], "完整剪枝相对 Full", "T(Full) / T(slot)",
         [("A", "通用"), ("B", "同步"), ("C", "压力")], [.8, 1, 1.2, 1.4, 1.6]),
        (panels[1], "第三级相对第二级", "T(capacity) / T(slot)",
         [("extra", "新增排除"), ("same", "未新增")], [.96, 1, 1.04, 1.08])]:
        ax.text(0, 1.24, title, fontsize=11, weight="bold", transform=ax.transAxes)
        ax.text(0, 1.095, subtitle, fontsize=9, color=GRAY, transform=ax.transAxes)
        ax.axvline(1, ls="--", lw=1, color=RUST)
        ax.set_xticks(ticks, [f"{t:g}" for t in ticks])
        labels = []
        for i, (group, label) in enumerate(groups):
            for idx, (platform, name, color, marker) in enumerate(SERIES):
                n, q1, med, q3 = data[platform, group]
                y = i + (idx - .5) * .39
                ax.plot([q1, q3], [y, y], lw=2, color=color, alpha=.62)
                ax.scatter([med], [y], s=24, marker=marker, color=color, zorder=3,
                           label=name if i == 0 else None)
                ax.text(q3 + .035 * (ticks[-1] - ticks[0]), y, f"{med:.3f}",
                        fontsize=8, color=color, va="center",
                        bbox={"facecolor": "white", "edgecolor": "none", "pad": .3})
            labels.append(f"{label}\n{n} 例")
        ax.set_yticks(range(len(groups)), labels)
        ax.set_ylim(len(groups) - .48, -.52)
        ax.set_xlim(ticks[0] - .08 * (ticks[-1] - ticks[0]), ticks[-1] + .26 * (ticks[-1] - ticks[0]))
        ax.grid(axis="x", color="#DEE7EC", lw=.55)
    panels[0].legend(loc="center left", bbox_to_anchor=(-.27, -.31), frameon=False, ncol=2)
    fig.text(.395, .056, "点为中位数，线为四分位区间。虚线右侧表示调度用时更短。", fontsize=8.5)
    finish(fig, output / "paired.png", plt)


def bar(ax, y, start, end, label, color, height=.62):
    ax.barh(y, end - start, left=start, height=height, color=color,
            edgecolor="white", linewidth=.85, zorder=2)
    ax.text((start + end) / 2, y, label, ha="center", va="center", fontsize=9, color="white")


def gap(evidence, output, plt):
    # The old interval, task duration and three final hops are the fixed Probe::Gap input.
    record, = rows(evidence / "gap.csv")
    start, limit, demand, bound, full = [round(float(record[k]), 8)
        for k in ("begin_s", "deadline_s", "demand_lower_s", "U_s", "full_eft_s")]
    if (start, limit, demand, bound, full) != (2, 5, 6, 10, 12):
        raise ValueError("Gap probe changed. Recheck examples/step52_cases.h.")
    fig, ax = plt.subplots(figsize=(8.2, 3.3))
    fig.subplots_adjust(left=.18, right=.955, top=.83, bottom=.182)
    ax.text(0, 1.09, "P5 的旧预约将输入截止时间从 8 s 提前到 5 s", transform=ax.transAxes,
            weight="bold", fontsize=11)
    for x in (limit, start+demand, bound):
        ax.axvline(x, ls="--", lw=.95, color=RUST)
    for i in range(3):
        bar(ax, 3, start+2*i, start+2*i+2, f"输入 {i+1}", BLUE)
    bar(ax, 2, limit, 7, "最晚计算", TEAL)
    bar(ax, 2, 7, bound, "旧预约", GRAY)
    bar(ax, 1, start, limit, "仅余 3 s", RUST)
    ax.text(5.15, 1, "无法容纳 6 s 服务", va="center", fontsize=9, color=RUST)
    bar(ax, 0, 7, bound, "旧预约", GRAY)
    bar(ax, 0, bound, full, "实际计算", INK)
    ax.set(yticks=[3, 2, 1, 0], yticklabels=["共享末跳", "计算截止反推", "收紧后的窗口", "完整试排核对"],
           xticks=[0, 2, 4, 5, 6, 7, 8, 10, 12], xlim=(0, 12), ylim=(-.55, 3.52), xlabel="时间（s）")
    ax.grid(axis="x", color="#DFE6ED")
    finish(fig, output / "gap.png", plt)


def timeline(evidence, output, plt):
    events = rows(evidence / "timeline.csv")
    fig, panels = plt.subplots(2, figsize=(8.2, 4.55), sharex=True)
    fig.subplots_adjust(left=.112, right=.969, top=.916, bottom=.135, hspace=.5)
    for ax, mode, name in zip(panels, ("full", "joint"), ("Full", "联合评分")):
        selected = [r for r in events if r["case"] == "C_p3_heavy_tail_3" and r["mode"] == mode]
        end = max(float(r["end"]) for r in selected)
        ax.text(0, 1.09, f"{name}    整图 {end:g} s", transform=ax.transAxes, size=11, weight="bold")
        for r in selected:
            task = int(r["task"])
            hop = r["type"] == "hop"
            label = {5: "J", 6: "X", 7: "Y"}.get(task, f"T{task}")
            color = {5: BLUE, 6: TEAL, 7: RUST}.get(task, GRAY)
            y = 0 if hop else 3 - int(r["resource"])
            bar(ax, y, float(r["start"]), float(r["end"]), ("→" if hop else "") + label, color, .79)
        ax.axvline(end, lw=1, color=RUST, ls="--")
        ax.set(yticks=[3, 2, 1, 0], yticklabels=["P0", "P1", "P2", "链路 0"], xlim=(0, 128),
               ylim=(-.55, 3.55), xticks=[0, 13, 24, 32, 43, 58, 69, 80.25, 90, 102, 112, 126])
        ax.grid(axis="x", color="#E0E7EA")
    panels[1].set_xticks(panels[1].get_xticks(), [f"{x:g}" for x in panels[1].get_xticks()])
    panels[1].set_xlabel("模拟时间（s）")
    finish(fig, output / "tail.png", plt)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence", type=Path, default=ROOT / "step7")
    parser.add_argument("--output", type=Path, default=ROOT.parent / "docs/step7/figures")
    parser.add_argument("--font", default="Microsoft YaHei", help="Installed CJK font")
    args = parser.parse_args()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.font_manager import findfont

    findfont(args.font, fallback_to_default=False)
    plt.rcParams.update({"font.family": args.font, "font.size": 9, "text.color": INK,
                         "axes.labelcolor": INK, "xtick.color": GRAY, "ytick.color": INK,
                         "axes.spines.top": False, "axes.spines.right": False,
                         "axes.spines.left": False, "axes.edgecolor": "#CBD5DD",
                         "xtick.major.size": 0, "ytick.major.size": 0, "axes.axisbelow": True})
    args.output.mkdir(parents=True, exist_ok=True)
    gap(args.evidence, args.output, plt)
    performance(args.output, plt)
    timeline(args.evidence, args.output, plt)
