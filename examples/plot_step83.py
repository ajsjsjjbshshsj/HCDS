"""Plot paired development timing ratios for each route policy."""
import argparse
import csv
from pathlib import Path

from plot_step82 import ROOT, SERIES

CONTRASTS = [("full", "both"), ("capacity", "both"), ("capacity", "basis"),
             ("basis", "pre"), ("pre", "both"), ("basis", "stop")]


def main():
    import matplotlib.pyplot as plt
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--font", default="Microsoft YaHei")
    args = parser.parse_args()
    ink = "#173751"
    muted = "#50667B"
    plt.rcParams.update({"font.family": args.font, "text.color": ink, "axes.labelcolor": ink,
                         "xtick.color": muted, "ytick.color": ink, "font.size": 11})
    fig, axes = plt.subplots(1, 2, figsize=(12.6, 6.2), sharex=True)
    fig.subplots_adjust(top=.75, left=.155, right=.97, bottom=.15, wspace=.12)
    fig.text(.04, .9, "路径查询减少后，调度时间如何变化？", fontsize=18, weight="bold")
    fig.text(.04, .836, "开发主组 160 例   /   轻量输出   /   每例每对 20 轮   /   虚线为等速", color=muted)
    for j, (build, label, color) in enumerate(SERIES):
        with (ROOT / "step83" / build / "groups.csv").open(encoding="ascii", newline="") as f:
            rows = {(r["a"], r["b"]): r for r in csv.DictReader(f) if r["group"] == "primary"}
        for ax, mode in zip(axes, ("cold", "cache")):
            for i, (a, b) in enumerate(CONTRASTS):
                r = rows[f"{a}.light.{mode}", f"{b}.light.{mode}"]
                if int(r["n"]) != 160:
                    raise ValueError("incomplete primary group")
                low, mid, high = (float(r[k]) for k in ("ratio_q1", "median_ratio", "ratio_q3"))
                y = i + (j - .5) * .36
                ax.plot([low, high], [y, y], color=color, linewidth=2)
                ax.scatter(mid, y, label=label if not i else None, color=color, s=38, zorder=3)
                ax.annotate(f"{mid:.3f}", (high, y), xytext=(6, 0), textcoords="offset points",
                            color=color, va="center", fontsize=10)
    for j, ax in enumerate(axes):
        ax.set_title(["无跨候选缓存", "同次调度内复用路径"][j], fontsize=13, pad=14, color=ink)
        ax.axvline(1, linestyle="--", color="#9AAFC0", zorder=0)
        ax.set_yticks(range(len(CONTRASTS)), [f"{a} / {b}" for a, b in CONTRASTS])
        ax.set_ylim(len(CONTRASTS) - .5, -.5)
        ax.tick_params(length=0, labelleft=not j, pad=7)
        ax.spines[:].set_visible(False)
        ax.grid(axis="x", color="#E2E9ED")
        ax.set_axisbelow(True)
    left, right = axes[0].get_xlim()
    axes[0].set_xlim(left, right + .12 * (right - left))
    fig.legend(*axes[0].get_legend_handles_labels(), loc="upper right", ncol=2,
               bbox_to_anchor=(.97, .916), frameon=False)
    fig.text(.04, .04, "点为逐例时间比 T(前者) / T(后者) 的中位数，横线覆盖中间 50% 的输入。大于 1 表示后者更快。",
             fontsize=10, color=muted)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(args.output, dpi=140)
    plt.close(fig)


if __name__ == "__main__":
    main()
