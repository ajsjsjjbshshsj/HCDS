"""Draw original English figures from verified tables. Only the two formal platforms enter panel A."""
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

from stats_ext import MAIN

BASE = Path(__file__).resolve().parent
OUT = BASE.parents[1] / "docs"
PLATFORMS = (("msvc", "Windows · x86-64", "#0A5E75", "o"),
             ("arm", "Linux · Arm64", "#AA4318", "s"))


def load(platform):
    with (BASE/"results"/platform/"summary.csv").open(encoding="ascii", newline="") as f:
        return {(r["group"], r["a"], r["b"]):r for r in csv.DictReader(f)}


def plot():
    plt.rcParams.update({"font.size":9, "pdf.fonttype":42, "axes.spines.top":False,
                         "axes.spines.right":False, "axes.spines.left":False,
                         "axes.edgecolor":"#566673", "ytick.major.size":0, "axes.axisbelow":True})
    fig, (a,b) = plt.subplots(2,1,figsize=(7.1,5.5), gridspec_kw={"height_ratios":[1.15,1]})
    fig.subplots_adjust(left=.225,bottom=.125,right=.97,top=.894,hspace=.62)
    for ax in (a,b):
        ax.grid(axis="x",lw=.45,color="#D4DFE7")
        ax.axvline(1,ls="--",color="#29373E",lw=.9)
    for j,(name,label,color,mark) in enumerate(PLATFORMS):
        rows = load(name)
        for i,(left,right) in enumerate(MAIN):
            r = rows["join",left,right]
            y = 3-i+.128-.256*j
            a.plot([float(r["adjusted_low"]),float(r["adjusted_high"])], [y,y], color=color,lw=2)
            a.scatter(float(r["median_ratio"]), y, marker=mark, color=color, edgecolor="white",
                      linewidth=.55,s=37,zorder=3,label=label if i==0 else None)
        for i,p in enumerate((8,16,32)):
            r = rows["join_p"+str(p),"fast","compact"]
            y = 2-i+.128-.256*j
            b.plot([float(r["ci_low"]),float(r["ci_high"])], [y,y],color=color,lw=2)
            b.scatter(float(r["median_ratio"]),y,marker=mark,color=color,
                      edgecolor="white",linewidth=.55,s=37,zorder=3)
    a.set(yticks=list(reversed(range(4))),yticklabels=[f"{x} / {y}" for x,y in MAIN],ylim=(-.45,3.5))
    b.set(yticks=[2,1,0],yticklabels=["8 processors","16 processors","32 processors"],ylim=(-.45,2.45))
    a.set_title("A   Four planned contrasts   /   99.375% intervals",loc="left",
                fontsize=10.5,pad=8,weight="bold",color="#153B50")
    b.set_title("B   fast / compact by simulated size   /   nominal 95% intervals",
                loc="left",fontsize=10.5,pad=8,weight="bold",color="#153B50")
    a.legend(loc="upper center",bbox_to_anchor=(.5,1.34),ncol=2,frameon=False)
    xmin = min(ax.get_xlim()[0] for ax in (a,b))
    xmax = max(ax.get_xlim()[1] for ax in (a,b))
    for ax in (a,b):
        ax.set_xlim(xmin,xmax)
    b.set_xlabel("Median planning-time ratio   ·   values above 1 favor the right method",labelpad=9)
    fig.savefig(OUT/"window_evidence.pdf",metadata={"CreationDate":None,"ModDate":None})
    fig.savefig(OUT/"window_evidence.png",dpi=600)


if __name__ == "__main__":
    plot()
