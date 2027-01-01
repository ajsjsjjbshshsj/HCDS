"""Draw the formal effects and unfiltered paired losses from the verified tables."""
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import PercentFormatter
from verify810 import CAT, HERE, DATA, records, read

INK="#142F43"
TEAL="#006C69"
BLUE="#3967A2"
BRICK="#B44329"
MUTED="#4D6575"
GRID="#D6E0E3"


def draw():
    effects={(r["layer"],r["a"],r["b"]):r for r in read(HERE/"tables/effects.csv")}
    design=read(CAT)
    m={(r["case"],r["method"]):float(r["makespan"]) for r in records(DATA,"runs")}
    plt.rcParams.update({"font.size":10,"text.color":INK,"axes.labelcolor":INK,"ytick.color":INK,
                         "xtick.color":MUTED,"axes.spines.right":False,"axes.spines.top":False,
                         "axes.spines.left":False,"pdf.fonttype":42,"ytick.major.size":0,
                         "axes.edgecolor":GRID,"axes.axisbelow":True})
    fig,(a,b)=plt.subplots(2,1,figsize=(10,8.1),gridspec_kw={"height_ratios":[1.15,1]})
    fig.subplots_adjust(top=.848,bottom=.132,left=.222,right=.946,hspace=.57)
    fig.text(.04,.95,"Scheduling quality and downside risk",fontsize=18,weight="bold")
    fig.text(.04,.915,"STEP 8.10    /    Six planning passes with a margin for switching away from Full",
             color=MUTED,fontsize=10)
    a.set_title("A    Reduction in simulated makespan",loc="left",weight="bold",pad=12)
    for ax in a,b:
        ax.xaxis.set_major_formatter(PercentFormatter(1,decimals=0))
        ax.grid(axis="x",color=GRID,linewidth=.65)
        ax.axvline(0,ls="--",lw=1,color=MUTED)
    controls=["full","both","ca_topo","peft","net6"]
    for f,dy,color,marker,label in [("general",.145,TEAL,"o","General"),("sync",-.145,BLUE,"s","Synchronous")]:
        for i,key in enumerate(controls):
            r=effects[f,key,"guard6"]
            x=float(r["reduction"])
            lo,hi=(1-1/float(r[k]) for k in ("adjlo","adjhi"))
            a.errorbar(x,4-i+dy,xerr=[[x-lo],[hi-x]],fmt=marker,color=color,ms=5,
                       elinewidth=1.8,capsize=3,label=label if i==0 else None)
            a.text(hi+.013,4-i+dy,f"{x:.1%}",color=color,va="center",fontsize=9)
    a.set_yticks(range(4,-1,-1),["Full","Step 8.9","ca_topo","PEFT (adapted)","Transit forecast (net6)"])
    a.set_xlim(-.04,.78)
    a.set_ylim(-.5,4.54)
    a.legend(loc="lower right",frameon=False,ncol=2)
    a.set_xlabel("Positive values favour the new policy. Intervals adjust for 18 comparisons.",labelpad=6)
    b.set_title("B    Per-configuration change relative to each control",loc="left",weight="bold",pad=12)
    b.set_yticks(range(5,-1,-1),["General / Full","General / Step 8.9","Sync / Full","Sync / PEFT",
                                "Public / base rate¹","Public / CCR 5¹"])
    for i,(f,key) in enumerate([("general","full"),("general","both"),("sync","full"),("sync","peft"),
                                ("public_native","full"),("public_high","full")]):
        ids=[r["case"] for r in design if r["family"]==f or
             (f.startswith("public_") and r["family"]=="public" and (r["target"]=="0")==f.endswith("native"))]
        shifts=sorted(1-m[c,"guard6"]/m[c,key] for c in ids)
        for j,x in enumerate(shifts):
            color=TEAL if x>0 else BRICK if x<0 else MUTED
            b.scatter(x,5-i+((j*7)%13-6)*.036,s=10,c=color,alpha=.62,linewidths=0)
    b.set_ylim(-.48,5.51)
    b.set_xlim(-1.19,1.01)
    b.set_xticks([-1,-.75,-.5,-.25,0,.25,.5,.75,1])
    b.text(.01,-.29,"Longer",color=BRICK,transform=b.transAxes,weight="bold")
    b.text(.99,-.29,"Shorter",color=TEAL,transform=b.transAxes,ha="right",weight="bold")
    fig.text(.04,.029,"¹ Public workflows compare against Full under two modelled bandwidths. Points at zero include ties.",
             color=MUTED,fontsize=9)
    for ext in ["pdf","png"]:
        fig.savefig(HERE.parents[1]/"docs"/("step810_effects."+ext),dpi=160)
    plt.close(fig)


if __name__=="__main__":
    draw()
