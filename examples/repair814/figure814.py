"""Plot only predeclared rack comparisons from the verified tables."""
import csv
from pathlib import Path

import matplotlib.pyplot as plt
from matplotlib.ticker import PercentFormatter

HERE=Path(__file__).resolve().parent


def read(name):
    with (HERE/"tables"/(name+".csv")).open(encoding="utf8") as src:
        return [r for r in csv.DictReader(src) if r["network"]=="rack" and r["layer"]!="skew"]


def draw():
    ink="#16354b"
    colors=["#007d74","#af501e"]
    plt.rcParams.update({"font.family":"DejaVu Sans","font.size":10,"text.color":ink,
                         "axes.labelcolor":ink,"xtick.color":ink,"ytick.color":ink,
                         "axes.edgecolor":"#ccd7de","pdf.fonttype":42})
    fig=plt.figure(figsize=(12,7.6),facecolor="white")
    grid=fig.add_gridspec(2,2,width_ratios=[1.2,1],left=.08,right=.95,bottom=.165,top=.795,
                          wspace=.49,hspace=.64)
    ax=fig.add_subplot(grid[:,0])
    m=fig.add_subplot(grid[0,1])
    t=fig.add_subplot(grid[1,1])
    fig.text(.047,.918,"Multi-hop order correction",size=23,weight="bold")
    fig.text(.048,.866,"Rack networks    /    72 held-out DAGs    /    144 configurations    /    864 multi-processor plans",size=11)
    errors={(r["layer"],r["stage"]):int(r["wrong"])/int(r["n"]) for r in read("predictions")}
    results={(r["layer"],r["metric"],r["ref"]):r for r in read("timing")+read("effects") if r["support"]}
    for j,k in enumerate(["general","sync"]):
        c=colors[j]
        fig.text(.655+.16*j,.925,["●  General   n = 40","●  Sync   n = 32"][j],color=c,weight="bold")
        y=[100*errors[k,a] for a in ("first","once","twice","final")]
        ax.plot(range(4),y,lw=2.3,marker="o",ms=7,color=c,markerfacecolor="white",markeredgewidth=2)
        for i,x in enumerate(y):
            if x or (i==2 and j):
                ax.text(i+(.11 if i==2 and x else 0),x+4,f"{x:.1f}%",color=c,ha="center",weight="bold",
                        bbox={"facecolor":"white","edgecolor":"none","pad":1})
        for a,metric,refs in ((m,"M",["zero7","chain_stop","floor_stop","once_raw"]),
                              (t,"T",["zero_stop","chain_stop","repair_all"])):
            for i,ref in enumerate(refs):
                r=results[k,metric,ref]
                def value(field):
                    ratio=float(r[field])
                    return 100*(1-1/ratio) if metric=="M" else ratio
                row=i+.15*(2*j-1)
                a.plot([value("adjlo"),value("adjhi")],[row,row],lw=2,color=c)
                a.scatter([value("effect")],[row],s=31,color=c,zorder=4)
    ax.text(3.08,4,"0.0%",color=ink,ha="center",weight="bold",
            bbox={"facecolor":"white","edgecolor":"none","pad":1})
    ax.set_title("A    Plans with an incorrect finish time",loc="left",weight="bold",pad=14)
    ax.set_xticks(range(4),["None (8.13)","One","Two","Stable"])
    ax.set_xlabel("Number of order corrections",labelpad=10)
    ax.set_xlim(-.28,3.28)
    ax.set_ylim(-4,106)
    ax.set_yticks(range(0,101,20))
    ax.yaxis.set_major_formatter(PercentFormatter(decimals=0))
    for a,title,line,labels,xlabel in [
            (m,"B    Simulated makespan",0,["Zero margin","Step 8.13","With floor","One correction"],
             "Reduction vs reference (%)"),
            (t,"C    Host planning time",1,["Pruned zero","Step 8.13","Unpruned"],
             "Reference / new method")]:
        a.set_title(title,loc="left",weight="bold",pad=12)
        a.set_yticks(range(len(labels)),labels)
        a.set_ylim(len(labels)-.55,-.45)
        a.set_xlabel(xlabel,labelpad=8)
        a.axvline(line,color="#768fa1",lw=1,ls="--")
    for a in (ax,m,t):
        a.set_axisbelow(True)
        a.grid(axis="y" if a==ax else "x",color="#e0e7ed",lw=.8)
        a.tick_params(length=0,pad=7)
        for side in ("top","left","right"):
            a.spines[side].set_visible(False)
    fig.text(.046,.068,"A   Exact comparison with independent replay.    B–C   Grouped estimates with simultaneous intervals across 20 tests.",size=9.5)
    fig.text(.046,.036,"B   Positive is better.    C   Ratios above 1 mean less planning time. Timings include correction and pruning.",size=9.5)
    for ext in ("png","pdf"):
        fig.savefig(HERE.parents[1]/"docs"/("step814_effects."+ext),dpi=150)


if __name__=="__main__":
    draw()
