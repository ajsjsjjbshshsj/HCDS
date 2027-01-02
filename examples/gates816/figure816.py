"""Grouped host-time ratios and the three kinds of work, from frozen results."""
import matplotlib
matplotlib.use("Agg")
from matplotlib import pyplot as plt
from matplotlib.lines import Line2D
from study816 import read, HERE, ROOT

FAMILIES=[("general","General",40),("sync","Synchronization",32)]
REFERENCES=[("repair_stop","Step 8.14"),("exact","Step 8.15"),("once","One correction"),
            ("j1s1","Fixed J + S"),("j1sa","Fixed J"),("j0sa","No J"),
            ("jas1","Fixed S"),("jas0","No S")]
PALETTE={"all":"#155e75","rack":"#b65022"}


def main():
    root=HERE/"tables"
    rows={(r["layer"],r["network"],r["ref"]):r for r in read(root/"timing.csv") if r["support"]}
    work={(r["layer"],r["method"]):r for r in read(root/"coverage.csv") if r["network"]=="all"}
    plt.rcParams.update({"font.size":10,"axes.spines.top":False,"axes.spines.right":False,
                         "axes.spines.left":False,"axes.edgecolor":"#cbd5e1",
                         "text.color":"#162b40","xtick.color":"#425a6c","ytick.color":"#162b40",
                         "pdf.fonttype":42})
    fig,ax=plt.subplots(2,2,figsize=(11.6,8.7),height_ratios=[3,1.25],sharex="row")
    fig.subplots_adjust(left=.163,right=.961,top=.812,bottom=.132,hspace=.65,wspace=.17)
    fig.text(.035,.943,"Adaptive checks   /   host scheduling cost",fontsize=19,weight="bold")
    fig.text(.035,.895,"Reference time divided by adaptive time. Values above 1 favor adaptive. Intervals adjust for all 32 comparisons.",fontsize=10.7)
    for j,(family,title,n) in enumerate(FAMILIES):
        a,b=ax[:,j]
        a.set_title(f"{title}   ·   {n} DAGs",loc="left",fontsize=12,weight="bold",pad=12)
        a.axvline(1,ls="--",color="#64748b",lw=1)
        a.axhline(4.5,color="#dae2e9",lw=.8)
        for i,(ref,label) in enumerate(REFERENCES):
            for net,color in PALETTE.items():
                r=rows[family,net,ref]
                x,lo,hi=(float(r[k]) for k in ("effect","adjlo","adjhi"))
                y=7-i+(.15 if net=="all" else -.15)
                a.errorbar(x,y,xerr=[[x-lo],[hi-x]],fmt="o",c=color,ms=5,capsize=3,
                           markerfacecolor=color if lo>1 else "white",lw=1.7)
        a.set_yticks(range(7,-1,-1),[k for _,k in REFERENCES] if not j else [""]*8)
        a.set_ylim(-.55,7.55)
        a.set_xlabel("Paired time ratio")
        base=work[family,"j1s1"]
        full=work[family,"adaptive"]
        b.set_title("Checks avoided relative to fixed J + S",loc="left",fontsize=11,weight="bold",pad=9)
        for y,k in enumerate(["checks","seal","join"]):
            v=100*(1-int(full[k])/int(base[k])) if int(base[k]) else 0
            b.barh(y,v,height=.54,color=["#508881","#6d849b","#155e75"][y])
            b.text(v+1,y,f"{v:.1f}%",va="center",fontsize=10)
        b.set_yticks(range(3),["Relaxations","S allowed","J enabled"] if not j else [""]*3)
        b.set_xlim(0,120)
        b.set_xticks([0,25,50,75,100])
        for p in (a,b):
            p.grid(axis="x",lw=.6,color="#e1e8ed")
            p.set_axisbelow(True)
            p.tick_params(axis="y",length=0,pad=8)
    legend=[Line2D([],[],marker="o",color=c,label=name) for c,name in zip(PALETTE.values(),["Both networks","Rack only"])]
    fig.legend(handles=legend,loc="upper right",bbox_to_anchor=(.974,.972),frameon=False)
    fig.text(.035,.045,"Filled points indicate supported speedups. Counts pool both networks. Rack is a subset of the combined sample.",fontsize=10)
    for suffix in ("png","pdf"):
        fig.savefig(ROOT/f"docs/step816_effects.{suffix}",dpi=150)
    plt.close(fig)
    tails(root)



def tails(root):
    """Zoom in on the incremental comparisons and keep all matched outliers."""
    fig,(a,b)=plt.subplots(1,2,figsize=(11.6,4.8),gridspec_kw={"width_ratios":[1,1.3]})
    fig.subplots_adjust(left=.143,right=.957,top=.75,bottom=.25,wspace=.36)
    fig.text(.03,.895,"What changes from Step 8.15?",fontsize=18,weight="bold")
    a.set_title("Time saved   ·   simultaneous intervals",loc="left",pad=14,weight="bold",fontsize=11)
    refs=[("general","all"),("general","rack"),("sync","all"),("sync","rack")]
    a.axvline(0,color="#64748b",ls="--",lw=1)
    for r in read(root/"timing.csv"):
        if r["ref"]!="exact" or r["support"]=="":
            continue
        x,lo,hi=[100*(1-1/float(r[k])) for k in ("effect","adjlo","adjhi")]
        y=3-refs.index((r["layer"],r["network"]))
        color=PALETTE[r["network"]]
        a.errorbar(x,y,xerr=[[x-lo],[hi-x]],fmt="o",c=color,ms=6,capsize=4,lw=2,
                   markerfacecolor=color if lo>0 else "white")
    a.set_ylim(-.5,3.5)
    a.set_yticks(range(3,-1,-1),["General · both","General · rack","Sync · both","Sync · rack"])
    a.set_xlabel("Paired reduction in time (%)")
    b.set_title("Cost of missed opportunities   ·   416 configurations",loc="left",pad=14,weight="bold",fontsize=11)
    points=[r for r in read(root/"sensitivity.csv") if r["ref"]=="exact" and r["target"]=="adaptive"]
    missed={}
    for r in read(root/"opportunities.csv"):
        c=r["case"]
        missed[c]=missed.get(c,0)+int(r["trials_missed"])
    b.axhline(0,color="#64748b",ls="--",lw=1)
    ordered=sorted(points,key=lambda r:float(r["loss"]))
    for i,r in enumerate(ordered):
        hit=missed[r["case"]]>0
        b.scatter(i+1,100*float(r["loss"]),s=12 if hit else 8,
                  color="#b65022" if hit else "#155e75",alpha=.87,edgecolors="none")
    b.annotate(ordered[-1]["case"]+"   +{:.1%}".format(float(ordered[-1]["loss"])),
               xy=(len(ordered),100*float(ordered[-1]["loss"])),xytext=(49,33),
               arrowprops={"arrowstyle":"->","color":"#b65022"},fontsize=9,color="#923713")
    b.set_xlabel("Configurations ordered by relative cost")
    b.set_ylabel("Additional time (%)")
    b.set_ylim(-13,48)
    for ax in (a,b):
        ax.grid(axis="x",lw=.6,color="#e1e8ed")
        ax.set_axisbelow(True)
        ax.tick_params(axis="y",length=0,pad=7)
    fig.text(.03,.065,"Left: positive values favor adaptive checks.     Right: orange points mark missed trial savings from disabling J.",fontsize=10)
    for ext in ("png","pdf"):
        fig.savefig(ROOT/f"docs/step816_tails.{ext}",dpi=140)
    plt.close(fig)

if __name__=="__main__":
    main()
