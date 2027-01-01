"""Plot formal paired intervals and all individual full-versus-both differences."""
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import PercentFormatter
from verify89 import read, DATA, CAT, records, HERE

dest=HERE.parents[1]/"docs"
ink="#153449"
teal="#006D6C"
brick="#B84F28"
blue="#396B9B"
grey="#657986"


def draw():
    effects=read(HERE/"tables/effects.csv")
    groups={r["case"]:r for r in read(CAT)}
    m={(r["case"],r["method"]):float(r["makespan"]) for r in records(DATA,"runs")}
    plt.rcParams.update({"font.size":9,"text.color":ink,"axes.labelcolor":ink,
                         "ytick.color":ink,"xtick.color":ink,"pdf.fonttype":42,
                         "axes.spines.right":False,"axes.spines.top":False,"axes.spines.left":False,
                         "ytick.major.size":0,"axes.edgecolor":grey,"axes.axisbelow":True})
    fig,axes=plt.subplots(2,1,figsize=(8.6,6.7),gridspec_kw={"height_ratios":[1.05,1]})
    fig.subplots_adjust(top=.9,bottom=.095,left=.24,right=.955,hspace=.58)
    a,b=axes
    for ax in axes:
        ax.grid(axis="x",color="#DBE4E8",linewidth=.6)
        ax.axvline(0,color=ink,lw=1,ls="--")
        ax.xaxis.set_major_formatter(PercentFormatter(xmax=100,decimals=0))
        ax.set_xlabel("Reduction in simulated makespan",labelpad=4)
    a.set_title("A   Which change helped?      Adjusted 99.17% intervals",fontsize=11.5,
                weight="bold",pad=16,loc="left")
    for i,(key,label) in enumerate([("general","General"),("sync","Synchronization")]):
        for j,(other,title) in enumerate([("full","Full"),("wide","Expanded trigger"),("wide_x","Expanded, X only")]):
            r=next(r for r in effects if r["layer"]==key and r["a"]==other and r["b"]=="both")
            x,l,h=(100*(1-1/float(r[k])) for k in ("R","adjusted_low","adjusted_high"))
            y=2-j+.155-i*.31
            col=teal if not i else blue
            a.plot([l,h],[y,y],lw=2,c=col)
            a.scatter([x],[y],s=41,marker="os"[i],c=col,edgecolor="white",lw=.6,zorder=3,
                      label=label if not j else None)
    a.set(yticks=[2,1,0],yticklabels=["Both vs. Full","Both vs. trigger only","Both vs. X only"],
          ylim=(-.43,2.44),xlim=(-3.6,6.2))
    a.legend(loc="upper right",bbox_to_anchor=(1,.56),frameon=False)
    b.set_title("B   Every configuration      Both vs. Full",fontsize=11.5,weight="bold",pad=17,loc="left")
    labels=[]
    for k,(name,f,crit) in enumerate([("General","general",None),("Synchronization","sync",None),
                                      ("Public, base","public","0"),("Public, CCR 5","public","5")]):
        xs=sorted(100*(1-m[c,"both"]/m[c,"full"]) for c,r in groups.items()
                  if r["family"]==f and (crit is None or r["target"]==crit))
        labels.append(name+"  ("+str(len(xs))+")")
        # Stack nearby observations with deterministic offsets, preserving exact x.
        levels=[0,.095,-.095,.19,-.19,.285,-.285]
        last=[-1e9]*len(levels)
        for x in xs:
            if x==0:
                continue
            i=next((i for i,t in enumerate(last) if x-t>.86),last.index(min(last)))
            last[i]=x
            b.scatter(x,3-k+levels[i],s=13,c=brick if x<0 else teal,alpha=.77,edgecolors="none")
        b.text(32,3-k,f"{sum(x>0 for x in xs)} / {xs.count(0)} / {sum(x<0 for x in xs)}",
               va="center",fontsize=8)
    b.text(32,3.52,"Win / tie / loss",fontsize=8,weight="bold")
    b.set(yticks=[3,2,1,0],yticklabels=labels,ylim=(-.5,3.7),xlim=(-32,45),xticks=range(-30,31,10))
    b.text(.01,-.39,"Left of zero is slower. Exact ties are counted at right and omitted from the dots.",
           transform=b.transAxes,fontsize=8,color=grey)
    fig.subplots_adjust(bottom=.153)
    fig.savefig(dest/"step89_effects.pdf",metadata={"CreationDate":None,"ModDate":None})
    fig.savefig(dest/"step89_effects.png",dpi=260)


if __name__=="__main__":
    draw()
