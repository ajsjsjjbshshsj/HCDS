"""Render the two gate denominators and directly paired net time from archived CSV."""
import argparse
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parent / "step85"


def primary(build, table):
    with (ROOT / build / f"{table}.csv").open(encoding="ascii", newline="") as f:
        return [r for r in csv.DictReader(f) if r["group"] == "primary"]


def main():
    import matplotlib.pyplot as plt
    from matplotlib.ticker import PercentFormatter

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--font", default="Microsoft YaHei")
    args = parser.parse_args()
    ink, note, blue, teal, rule = "#143554", "#526882", "#29649B", "#137A70", "#DCE6EC"
    plt.rcParams.update({"font.family": args.font, "text.color": ink, "axes.labelcolor": ink,
                         "xtick.color": note, "ytick.color": ink, "font.size": 11})
    fig, (left, right) = plt.subplots(1, 2, figsize=(14.5, 6))
    fig.subplots_adjust(left=.11, right=.945, top=.71, bottom=.24, wspace=.60)
    fig.text(.035, .898, "自适应检查保留了多少剪枝机会，实际调度是否更快？",
             fontsize=18, weight="bold")
    fig.text(.035, .825, "开发主组 160 例    /    轻量输出    /    不跨候选缓存路径    /    每例每对 20 轮",
             color=note)
    rows = primary("msvc", "gates")
    if rows != primary("gcc", "gates"):
        raise ValueError("gate counts differ")
    one, two = [r for r in rows if r["method"] == "multi"]
    counts = [[int(r[k]) for k in ("arrived", "enabled", "hits")] for r in (one, two)]
    left.set_title("两个检查阶段的实际位置数", pad=16, fontsize=13)
    left.set_yticks([0, 1, 2, 3.45, 4.45, 5.45],
                    ["单窗到达", "启用", "命中", "子窗到达", "启用", "命中"])
    left.set_xlim(0, max(counts[0])*1.23)
    for j, layer in enumerate(counts):
        for k, value in enumerate(layer):
            loc = j*3.45+k
            left.barh(loc, value, color=["#B5C8D7", blue, teal][k], height=.68)
            left.text(value+95, loc, f"{value:,}", va="center", weight="bold")
    left.invert_yaxis()
    right.set_title("配对时间比中位数相对 1 的偏移", pad=16, fontsize=13)
    contrasts = ["capacity / single", "capacity / multi", "tight / single",
                 "fast / multi", "single / multi", "predict / multi"]
    right.set_yticks(range(len(contrasts)), contrasts)
    right.axvline(0, color=note, lw=.9)
    offsets = []
    for key, label, color, shift in [("msvc", "MSVC", blue, -.18), ("gcc", "GCC", teal, .18)]:
        pairs = {(x["a"], x["b"]):float(x["median_ratio"]) for x in primary(key, "groups")}
        values = [pairs[tuple(s+".light.cold" for s in p.split(" / "))]-1 for p in contrasts]
        offsets.extend(values)
        for i, value in enumerate(values):
            right.barh(i+shift, value, height=.32, color=color, label=label if i == 0 else None)
            right.annotate(f"{100*value:+.2f}%", (value, i+shift), fontsize=9, va="center",
                           ha="left" if value >= 0 else "right", textcoords="offset points",
                           xytext=(4 if value >= 0 else -4, 0))
    span = max(max(map(abs, offsets)), .002)
    right.set_xlim(min(0, min(offsets))-span*.39, max(0, max(offsets))+span*.39)
    right.invert_yaxis()
    right.xaxis.set_major_formatter(PercentFormatter(1, decimals=1))
    right.legend(loc="upper center", ncol=2, frameon=False, bbox_to_anchor=(.5, -.115))
    for ax in (left, right):
        ax.set_axisbelow(True)
        ax.grid(axis="x", color=rule)
        ax.tick_params(length=0, pad=7)
        for spine in ax.spines.values():
            spine.set_visible(False)
    fig.text(.035, .065, f"子窗实际到达位置中有 {two['possible']} 次可排除机会。冻结规则跳过全部子窗检查。"
             "    右图为 T(前者) / T(后者) 的中位数减 1，负值表示后者更慢。",
             color=note, fontsize=10)
    args.output.parent.mkdir(exist_ok=True, parents=True)
    fig.savefig(args.output, dpi=140, facecolor="white")
    plt.close(fig)


if __name__ == "__main__":
    main()
