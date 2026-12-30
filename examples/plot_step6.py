"""Rebuild the Step 6 figures from the paired CSVs. Requires a Chinese font."""
import argparse
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
from matplotlib import font_manager, pyplot as plt

from summarize_step6 import ROOT, aggregate, load, verify

INK, GRAY, LINE = "#142943", "#435875", "#D4DFE8"
TEAL, ORANGE, BLUE = "#00796C", "#B94E16", "#315DA4"


def title(fig, heading, caption):
    fig.text(.04, .91, heading, size=18, weight="bold", color=INK)
    fig.text(.04, .84, caption, size=10.5, color=GRAY)


def timing(path, summary):
    fig, ax = plt.subplots(figsize=(10, 5.3))
    fig.subplots_adjust(left=.20, right=.95, top=.77, bottom=.18)
    title(fig, "三级剪枝的主要收益来自无排队下界",
          "正式留出 800 例    /    点为配对加速比中位数，线为第 25 至 75 百分位")
    rows = {(r["mode"], r["platform"]): r for r in summary["timing"]
            if r["group"] == "primary" and r["baseline"] == "full"}
    methods = ("ordered", "lower", "capacity", "slot")
    ax.axvline(1, color=GRAY, lw=1, ls="--")
    for j, (name, color) in enumerate((("msvc", TEAL), ("gcc", BLUE))):
        for k, method in enumerate(methods):
            r = rows[method, name]
            y = 3 - k + (.14 if j == 0 else -.14)
            ax.plot([r["q1"], r["q3"]], [y, y], color=color, lw=2.5)
            ax.scatter([r["median_ratio"]], [y], color=color, s=48, zorder=3,
                       label=name.upper() if k == 0 else None)
            ax.text(r["q3"] + .022, y, f'{r["median_ratio"]:.3f}', color=color, va="center", size=10,
                    bbox=dict(facecolor="white", edgecolor="none", pad=1))
    ax.set_yticks([3, 2, 1, 0], ["仅排序", "无排队下界", "加链路容量", "加计算空隙"])
    ax.set_ylim(-.45, 3.5)
    ax.set_xlim(.72, 1.65)
    ax.legend(frameon=False, loc="upper right", ncol=2)
    ax.set_xlabel("原 Full 耗时 / 当前策略耗时        大于 1 表示调度更快", color=GRAY, labelpad=9)
    ax.grid(axis="x", color=LINE, lw=.6)
    ax.set_axisbelow(True)
    ax.tick_params(colors=INK, length=0, pad=10)
    ax.spines[:].set_visible(False)
    fig.savefig(path / "step6_time.png", dpi=175)
    plt.close(fig)


def tail(path):
    example = "C_p3_heavy_tail_3"
    with (ROOT / "holdout/events.csv").open(encoding="ascii") as f:
        records = {(r["mode"], int(r["task"])): r for r in csv.DictReader(f)
                   if r["case"] == example and r["type"] == "task"}
    fig, ax = plt.subplots(figsize=(10, 5.3))
    fig.subplots_adjust(left=.22, right=.95, top=.77, bottom=.15)
    title(fig, "汇合任务提前结束，整图却晚了 19.75 秒",
          "机制压力测试    /    C_p3_heavy_tail_3    /    实际重放区间，虚线为原 Full 的完成时刻")
    end = max(float(r["end"]) for (mode, _), r in records.items() if mode == "full")
    ax.axvline(end, color=GRAY, lw=1, ls="--")
    ax.axhline(3, color=LINE, lw=1)
    labels, levels = [], []
    for offset, mode in ((6, "full"), (2, "joint")):
        for idx, (id_, name, color) in enumerate([(5, "汇合 J", TEAL), (6, "竞争 X", BLUE), (7, "后排 Y", ORANGE)]):
            r = records[mode, id_]
            a, b = float(r["start"]), float(r["end"])
            y = offset - idx
            levels.append(y)
            labels.append(f'{name}    P{r["resource"]}')
            ax.barh(y, b-a, left=a, height=.62, color=color, zorder=2)
            ax.text((a+b)/2, y, f"{a:g}–{b:g}", color="white", ha="center", va="center", size=10)
    for y, label in [(5, "Full"), (1, "联合")]:
        ax.text(-.26, y, label, transform=ax.get_yaxis_transform(), size=12, weight="bold", color=INK, va="center")
    ax.set_yticks(levels, labels)
    ax.set_xlim(25, 130)
    ax.set_xlabel("模拟时刻（秒）", color=GRAY, labelpad=7)
    ax.grid(axis="x", color=LINE, lw=.6)
    ax.tick_params(colors=INK, length=0, pad=9)
    ax.spines[:].set_visible(False)
    fig.savefig(path / "step6_tail.png", dpi=175)
    plt.close(fig)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    fonts = {f.name for f in font_manager.fontManager.ttflist}
    choices = ["Microsoft YaHei", "Noto Sans CJK SC", "Source Han Sans SC", "SimHei"]
    font = next((f for f in choices if f in fonts), None)
    if not font:
        parser.error("Install a Chinese font such as Noto Sans CJK SC")
    plt.rcParams["font.family"] = font
    data = load()
    verify(data)
    args.output.mkdir(parents=True, exist_ok=False)
    timing(args.output, aggregate(data))
    tail(args.output)
