"""Plot the two measurement effects from the validated Step 8.2 tables."""
import argparse
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SERIES = [("msvc", "MSVC", "#226399"), ("gcc", "GCC", "#007970")]


def main():
    import matplotlib.pyplot as plt
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--font", default="Microsoft YaHei")
    args = parser.parse_args()
    ink = "#19344C"
    plt.rcParams.update({"font.family": args.font, "text.color": ink, "axes.labelcolor": ink,
                         "xtick.color": ink, "ytick.color": ink, "font.size": 11})
    fig, axes = plt.subplots(1, 2, figsize=(12.4, 5.3))
    fig.subplots_adjust(top=.72, left=.155, right=.96, bottom=.16, wspace=.53)
    fig.text(.033, .907, "交换执行先后会改变多少次快慢判断？保存候选明细要多花多少时间？",
             fontsize=17, weight="bold")
    fig.text(.033, .833, "开发主组 160 例   /   每例每对 20 轮   /   无跨候选路由缓存", color="#50667B")
    pairs = [("full", "capacity"), ("full", "slot"), ("lower", "capacity"),
             ("lower", "slot"), ("capacity", "slot")]
    methods = ["full", "ordered", "lower", "capacity", "slot"]
    for j, (build, name, color) in enumerate(SERIES):
        with (ROOT / "step82" / build / "groups.csv").open(encoding="ascii", newline="") as f:
            rows = {(r["a"], r["b"]): r for r in csv.DictReader(f) if r["group"] == "primary"}
        left = [rows[a+".light.cold", b+".light.cold"] for a, b in pairs]
        right = [rows[m+".detail.cold", m+".light.cold"] for m in methods]
        if any(int(r["n"]) != 160 for r in left + right):
            raise ValueError("the figure requires complete comparisons")
        for col, values in enumerate(([int(r["order_flip"]) for r in left],
                                      [100 * (float(r["median_ratio"]) - 1) for r in right])):
            bars = axes[col].barh([k + (j-.5)*.34 for k in range(5)], values, .27, label=name, color=color)
            labels = [str(v) if col == 0 else f"{v:.2f}%" for v in values]
            axes[col].bar_label(bars, labels=labels, padding=4, fontsize=10)
    for ax, title, labels in zip(axes, ("A    AB 和 BA 严格反向的例数（轻量）",
                                      "B    明细相对轻量的时间增幅中位数"),
                                 ([f"{a} / {b}" for a, b in pairs], methods)):
        ax.set_title(title, loc="left", color=ink, weight="bold", fontsize=12, pad=14)
        ax.set_yticks(range(5), labels)
        ax.invert_yaxis()
        ax.spines[:].set_visible(False)
        ax.grid(axis="x", color="#E2E9ED")
        ax.set_axisbelow(True)
        ax.tick_params(length=0, pad=6)
    axes[0].set_xlim(0, 160)
    axes[0].set_xticks([0, 40, 80, 120, 160])
    axes[1].set_xlim(0, 4.15)
    axes[1].set_xticks(range(5), [f"{i}%" for i in range(5)])
    fig.legend(*axes[0].get_legend_handles_labels(), loc="upper right", ncol=2,
               bbox_to_anchor=(.97, .872), frameon=False)
    fig.text(.033, .035, "左图要求同一输入的两种顺序中位比严格分居 1 两侧。右图仅含调度器内部生成明细的成本，不含文件写入。",
             fontsize=10, color="#50667B")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(args.output, dpi=145)
    plt.close(fig)


if __name__ == "__main__":
    main()
