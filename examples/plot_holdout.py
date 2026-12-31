"""Plot all prespecified Step 8.7 tests. Read only the reconstructed group tables."""
import argparse
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
from matplotlib import font_manager, pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.ticker import MaxNLocator, FormatStrFormatter

BASE = Path(__file__).resolve().parent / "step87"
TESTS = (("primary","tight","fast","单窗 / 多窗"),
         ("primary","capacity","multi","容量 / 自适应"),
         ("target","lower","fast","下界 / 多窗"),
         ("target","lower","multi","下界 / 自适应"))


def rows(tag):
    with (BASE/tag/"groups.csv").open(encoding="ascii", newline="") as f:
        data = {(r["group"],r["a"].split(".")[0],r["b"].split(".")[0]):r
                for r in csv.DictReader(f) if r["confirmatory"] == "1"}
    if set(data) != {test[:3] for test in TESTS}:
        raise ValueError("missing or changed confirmatory tests")
    return data


def plot(output):
    fonts = {f.name for f in font_manager.fontManager.ttflist}
    name = next((f for f in ("Microsoft YaHei","Noto Sans CJK SC","PingFang SC",
                             "WenQuanYi Zen Hei","SimHei") if f in fonts),None)
    if not name:
        raise ValueError("需要中文字体，例如 Microsoft YaHei 或 Noto Sans CJK SC")
    ink = "#142e43"
    plt.rcParams.update({"font.family":name, "font.size":11,"text.color":ink,"xtick.color":ink})
    fig, ax = plt.subplots(figsize=(12.6,6.7))
    fig.subplots_adjust(left=.285,right=.725,top=.735,bottom=.185)
    info = {tag:rows(tag) for tag in ("msvc","gcc")}
    colors = {"msvc":"#12589a","gcc":"#bc5424"}
    fig.text(.044,.904,"独立留出集上的四项调度时间比较",weight="bold",fontsize=21)
    fig.text(.045,.844,"横轴为 T(左方) / T(右方) 的配对中位比。虚线右侧表示右方更快。每次重采样保留同一基础图的全部变体。")
    fig.text(.046,.759,"负载与对照",weight="bold")
    fig.text(.752,.759,"中位比   [95% 区间]",weight="bold")
    fig.text(.926,.759,"慢例",weight="bold")
    ax.set_ylim(3.5,-.5)
    ax.set_yticks([])
    ax.spines[:].set_visible(False)
    ax.grid(axis="x",color="#e4ebf0",lw=.85)
    ax.axvline(1,color="#4f677b",lw=1.4,ls="--")
    ax.tick_params(length=0,pad=7)
    ax.xaxis.set_major_locator(MaxNLocator(6))
    ax.xaxis.set_major_formatter(FormatStrFormatter("%.2f"))
    for j,(group,a,b,title) in enumerate(TESTS):
        if j == 2:
            fig.add_artist(Line2D([.046,.965],[.46,.46],color="#c2d1d9",lw=.8))
        ax.text(-.54,j, title, transform=ax.get_yaxis_transform(),va="center",weight="bold",size=12)
        ax.text(-.54,j+.245, "主组 · 40 个基础图" if group=="primary" else "高入度共享 · 20 个基础图",
                transform=ax.get_yaxis_transform(),va="center",color="#516d80",size=9.5)
        for tag,offset,marker in (("msvc",-.16,"o"),("gcc",.16,"D")):
            r = info[tag][group,a,b]
            if int(r["missing"]):
                raise ValueError("incomplete interval")
            color = colors[tag]
            y = j + offset
            ratio,lo,hi,lower,upper = (float(r[k]) for k in
                    ("median_ratio","ci_low","ci_high","adjusted_low","adjusted_high"))
            ax.hlines(y,lower,upper,color=color,lw=1.3)
            ax.vlines([lower,upper],y-.045,y+.045,color=color,lw=1.2)
            ax.hlines(y,lo,hi,color=color,lw=5)
            ax.scatter([ratio],[y],s=60,color=color,edgecolor="white",marker=marker,zorder=4)
            for x,text in ((-.144,tag.upper()),(1.060,f"{ratio:.3f}   [{lo:.3f}, {hi:.3f}]"),
                           (1.458,r["worse"]+"/"+r["n"])):
                ax.text(x,y,text,va="center",transform=ax.get_yaxis_transform(),size=10,color=color)
    fig.text(.046,.049,"粗线为 95% 配对区间，细线为八项检验调整后的 99.375% 区间。慢例按右方耗时较长的配置计数。",size=10)
    output.parent.mkdir(parents=True,exist_ok=True)
    fig.savefig(output,dpi=160)
    plt.close(fig)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("output",type=Path)
    plot(ap.parse_args().output)
