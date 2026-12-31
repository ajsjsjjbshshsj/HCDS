"""Plot Step 8.4 paired timing and incremental work, directly from the archives."""
import argparse
import csv

from pathlib import Path

from plot_step82 import ROOT, SERIES

METHODS = ["tight", "suffix", "limited", "fast"]
LABELS = ["直接紧窗", "共同截止后缀", "异截止限四窗", "完整多窗"]


def primary(build, filename):
    with (ROOT / "step84" / build / filename).open(encoding="ascii", newline="") as f:
        return [r for r in csv.DictReader(f) if r["group"] == "primary"]


def main():
    import matplotlib.pyplot as plt
    from matplotlib.ticker import PercentFormatter
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--font", default="Microsoft YaHei")
    args = parser.parse_args()
    ink, gray, rule = "#173751", "#486179", "#E3EAF0"
    plt.rcParams.update({"font.family": args.font, "text.color": ink, "axes.labelcolor": ink,
                         "xtick.color": gray, "ytick.color": ink, "font.size": 11})
    fig, (left, right) = plt.subplots(1, 2, figsize=(13.6, 5.9))
    fig.subplots_adjust(left=.15, right=.965, wspace=.54, top=.7, bottom=.22)
    fig.text(.035, .89, "子窗多排除了多少位置，检查成本能否收回？", fontsize=18, weight="bold")
    fig.text(.035, .82, "开发主组 160 例   /   轻量输出   /   不跨候选缓存路径   /   每例每对 20 轮",
             color=gray)
    cuts = None
    times = []
    for build, name, color in SERIES:
        counts = {r["b"]: int(r["added"]) for r in primary(build, "gains.csv")
                  if r["a"] == "capacity" and not int(r["lost"])}
        if cuts is not None and cuts != counts:
            raise ValueError("builds disagree on additional cuts")
        cuts = counts
        groups = {(r["a"], r["b"]): r for r in primary(build, "groups.csv")}
        pairs = [("capacity", "tight"), ("tight", "suffix"), ("tight", "fast"), ("prop", "propfast")]
        sample = [groups[a+".light.cold", b+".light.cold"] for a, b in pairs]
        if any(int(r["n"]) != 160 for r in sample):
            raise ValueError("missing comparisons")
        times.append((name, color, [float(r["median_ratio"]) - 1 for r in sample]))

    values = [cuts[m] for m in METHODS]
    single = values[0]
    left.barh(range(4), [single] * 4, .48, color="#9DB9CD", label="截止收紧")
    left.barh(range(4), [x - single for x in values], .48, left=single,
              color="#0F7068", label="子窗增量")
    for i, x in enumerate(values):
        left.text(x + 1, i, f"{x}", va="center", weight="bold")
        if x > single:
            left.text((x + single) / 2, i, f"+{x-single}", va="center",
                      ha="center", color="white", fontsize=10)
    left.set_yticks(range(4), LABELS)
    left.set_title("相对原单窗 capacity 新增排除的位置数", loc="left", pad=17, fontsize=12)
    left.set_xlim(0, max(values)*1.14)
    left.set_xticks(range(0, max(values)+1, 10))

    for j, (name, color, data) in enumerate(times):
        bars = right.barh([i + (j-.5)*.34 for i in range(4)], data, .26, label=name, color=color)
        right.bar_label(bars, labels=[f"{x:+.1%}" for x in data], padding=4, fontsize=10)
    limits = [0] + [v for _, _, xs in times for v in xs]
    span = max(limits) - min(limits)
    right.set_xlim(min(limits) - span*.30, max(limits) + span*.10)
    right.set_yticks(range(4), ["capacity / tight", "tight / suffix", "tight / fast", "prop / propfast"])
    right.xaxis.set_major_formatter(PercentFormatter(1, decimals=1))
    right.axvline(0, linewidth=1, color="#71879A")
    right.set_title("配对时间比中位数相对 1 的偏移", loc="left", pad=17, fontsize=12)
    for ax in (left, right):
        ax.set_ylim(3.5, -.5)
        ax.spines[:].set_visible(False)
        ax.grid(axis="x", color=rule)
        ax.set_axisbelow(True)
        ax.tick_params(length=0, pad=6)
        ax.legend(frameon=False, ncol=2, loc="upper center", bbox_to_anchor=(.5, -.10), fontsize=10)
    fig.text(.035, .035, "左图按同一位置去重。右图为 T(前者) / T(后者) 的中位数减 1，负值表示后者更慢。prop 两组都启用上游传播。",
             fontsize=10, color=gray)
    args.output.parent.mkdir(exist_ok=True, parents=True)
    fig.savefig(args.output, dpi=135)
    plt.close(fig)


if __name__ == "__main__":
    main()
