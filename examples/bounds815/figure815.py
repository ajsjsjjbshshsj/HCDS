"""Grouped host-time ratios and the three kinds of work, from frozen results."""
import matplotlib
matplotlib.use("Agg")
from matplotlib import pyplot as plt
from matplotlib.lines import Line2D
from study815 import read, HERE, ROOT

FAMILIES=[("general","General",40),("sync","Synchronization",32)]
REFERENCES=[("repair_stop","Step 8.14"),("once","One correction"),("off","All off"),
            ("join_seal","Without P"),("probe_seal","Without J"),("probe_join","Without S")]
PALETTE={"all":"#155e75","rack":"#b65022"}


def main():
    root=HERE/"tables"
    rows={(r["layer"],r["network"],r["ref"]):r for r in read(root/"timing.csv") if r["support"]}
    work={(r["layer"],r["method"]):r for r in read(root/"coverage.csv") if r["network"]=="all"}
    plt.rcParams.update({"font.size":10,"axes.spines.top":False,"axes.spines.right":False,
                         "axes.spines.left":False,"axes.edgecolor":"#cbd5e1",
                         "text.color":"#162b40","xtick.color":"#425a6c","ytick.color":"#162b40",
                         "pdf.fonttype":42})
    fig,ax=plt.subplots(2,2,figsize=(11.4,7.7),height_ratios=[3,1.25],sharex="row")
    fig.subplots_adjust(left=.163,right=.961,top=.812,bottom=.132,hspace=.65,wspace=.17)
    fig.text(.035,.943,"Exact seven-plan selection   /   host scheduling cost",fontsize=19,weight="bold")
    fig.text(.035,.895,"Reference time divided by exact time. Values above 1 favor exact. Intervals adjust for all 24 comparisons.",fontsize=10.7)
    for j,(family,title,n) in enumerate(FAMILIES):
        a,b=ax[:,j]
        a.set_title(f"{title}   ·   {n} DAGs",loc="left",fontsize=12,weight="bold",pad=12)
        a.axvline(1,ls="--",color="#64748b",lw=1)
        a.axhline(2.5,color="#dae2e9",lw=.8)
        for i,(ref,label) in enumerate(REFERENCES):
            for net,color in PALETTE.items():
                r=rows[family,net,ref]
                x,lo,hi=(float(r[k]) for k in ("effect","adjlo","adjhi"))
                y=5-i+(.15 if net=="all" else -.15)
                a.errorbar(x,y,xerr=[[x-lo],[hi-x]],fmt="o",c=color,ms=5,capsize=3,
                           markerfacecolor=color if lo>1 else "white",lw=1.7)
        a.set_yticks(range(5,-1,-1),[k for _,k in REFERENCES] if not j else [""]*6)
        a.set_ylim(-.55,5.55)
        a.set_xlabel("Paired time ratio")
        base=work[family,"repair_stop"]
        full=work[family,"exact"]
        b.set_title("Work avoided relative to Step 8.14",loc="left",fontsize=11,weight="bold",pad=9)
        for y,k in enumerate(["sweeps","trials","probes"]):
            v=100*(1-int(full[k])/int(base[k]))
            b.barh(y,v,height=.54,color=["#508881","#6d849b","#155e75"][y])
            b.text(v+1,y,f"{v:.1f}%",va="center",fontsize=10)
        b.set_yticks(range(3),["Sweeps","Trials","Probes"] if not j else [""]*3)
        b.set_xlim(0,100)
        for p in (a,b):
            p.grid(axis="x",lw=.6,color="#e1e8ed")
            p.set_axisbelow(True)
            p.tick_params(axis="y",length=0,pad=8)
    legend=[Line2D([],[],marker="o",color=c,label=name) for c,name in zip(PALETTE.values(),["Both networks","Rack only"])]
    fig.legend(handles=legend,loc="upper right",bbox_to_anchor=(.974,.972),frameon=False)
    fig.text(.035,.045,"Filled points indicate supported speedups. Work counts pool both networks. Rack is a subset of the combined sample.",fontsize=10)
    for suffix in ("png","pdf"):
        fig.savefig(ROOT/f"docs/step815_effects.{suffix}",dpi=150)
    plt.close(fig)


if __name__=="__main__":
    main()
