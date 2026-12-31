"""Rebuild the structural comparison from checked Step 8.6 result tables."""
import argparse
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
from matplotlib import font_manager, pyplot as plt
from matplotlib.ticker import PercentFormatter

ROOT = Path(__file__).resolve().parent / "step86"
GROUPS = [
    ("low", "入度 2–8"),
    ("high_direct", "高入度 · 直连"),
    ("high_last", "高入度 · 共享末跳"),
    ("high_middle", "高入度 · 共享中间跳与末跳"),
    ("large", "大图 · 至少 500 个任务"),
    ("public_native", "公开记录 · 基准带宽"),
    ("public_scaled", "公开记录 · CCR 调至 5"),
]


def load(build, name):
    with (ROOT / build / (name + ".csv")).open(encoding="ascii", newline="") as f:
        return {row["group"]: row for row in csv.DictReader(f)
                if row["a"].split(".")[0] == "tight" and row["b"].split(".")[0] == "fast"}


def plot(output):
    fonts = {f.name for f in font_manager.fontManager.ttflist}
    chosen = next((x for x in ("Microsoft YaHei", "Noto Sans CJK SC", "SimHei",
                                "PingFang SC", "WenQuanYi Zen Hei") if x in fonts), None)
    if not chosen:
        raise ValueError("需要中文字体，如 Microsoft YaHei 或 Noto Sans CJK SC")
    plt.rcParams.update({"font.family": chosen, "font.size": 11, "text.color": "#193044",
                         "axes.titlecolor": "#193044", "xtick.color": "#485e71",
                         "ytick.color": "#193044"})
    gains = load("msvc", "gains")
    if gains != load("gcc", "gains"):
        raise ValueError("cross-build pruning counts differ")
    fig, (a, b) = plt.subplots(1, 2, figsize=(13, 6.5))
    fig.subplots_adjust(left=.228, right=.97, top=.735, bottom=.18, wspace=.16)
    fig.text(.035, .905, "多窗能排除更多候选，检查开销却抵消了收益", fontsize=21, weight="bold")
    fig.text(.036, .843, "Step 8.6   /   固定单窗 tight 与固定多窗 fast 同序、同缓存配对。高入度指主矩阵中 k 为 16 或 32。")
    a.set_title("新增排除占单窗保留位置的比例", loc="left", pad=15, weight="bold")
    b.set_title("调度时间比  T(tight) / T(fast)", loc="left", pad=15, weight="bold")
    for ax in (a, b):
        ax.set_ylim(len(GROUPS) - .5, -.5)
        ax.spines[:].set_visible(False)
        ax.set_axisbelow(True)
        ax.tick_params(length=0, pad=9)
        ax.grid(axis="x", color="#dfe7ec", linewidth=.8)
    a.set_yticks(range(len(GROUPS)), [f"{name}  ({gains[k]['n']})" for k, name in GROUPS])
    b.set_yticks([])
    a.set_xlim(0, .035)
    a.set_xticks([0, .01, .02, .03])
    a.xaxis.set_major_formatter(PercentFormatter(1, decimals=0))
    b.set_xlim(.74, 1.035)
    b.set_xticks([.75, .80, .85, .90, .95, 1])
    b.axvline(1, linestyle="--", color="#485e71", lw=1)
    for i, (key, _) in enumerate(GROUPS):
        row = gains[key]
        share = int(row["added"]) / int(row["kept_a"])
        a.barh(i, share, color="#197e79", height=.49)
        a.text(share + .0006, i, f"{int(row['added']):,} / {int(row['kept_a']):,}",
               va="center", fontsize=10)
    for build, color, shift, marker in (("msvc", "#2457a6", -.13, "o"), ("gcc", "#bc501d", .13, "D")):
        data = load(build, "groups")
        b.scatter([float(data[key]["median_ratio"]) for key, _ in GROUPS],
                  [i + shift for i in range(len(GROUPS))], color=color, marker=marker,
                  label=build.upper(), s=47, zorder=4)
    b.legend(loc="upper left", bbox_to_anchor=(-.04, -.113), ncol=2, frameon=False)
    fig.text(.035, .055, "括号内为开发配置数。同源变体相关。时间比低于 1 表示多窗更慢。", fontsize=10)
    output.parent.mkdir(exist_ok=True, parents=True)
    fig.savefig(output, dpi=155)
    plt.close(fig)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    plot(parser.parse_args().output)
