"""Draw the predeclared contrasts, observed losses and measured planning cost."""
import csv
from pathlib import Path
import matplotlib.pyplot as plt

HERE=Path(__file__).resolve().parent
COLORS=("#087773","#9b4b14")
LAYERS=("general","sync")


def table(name):
    with (HERE/"tables"/(name+".csv")).open(encoding="ascii") as f:
        return {(r["layer"],r["a"],r["b"]):r for r in csv.DictReader(f)}


def draw():
    effects=table("effects")
    times=table("cost")
    plt.rcParams.update({"font.family":"DejaVu Sans","font.size":10,"axes.spines.top":False,
                         "axes.spines.right":False,"axes.spines.left":False,
                         "axes.edgecolor":"#b5bec5","text.color":"#162e42",
                         "axes.labelcolor":"#34475b","xtick.color":"#34475b","ytick.color":"#34475b",
                         "pdf.fonttype":42})
    fig=plt.figure(figsize=(12,7.6),facecolor="white")
    grid=fig.add_gridspec(2,2,width_ratios=[1.28,1],left=.17,right=.97,top=.78,bottom=.17,
                          wspace=.49,hspace=.65)
    ax=fig.add_subplot(grid[:,0])
    loss=fig.add_subplot(grid[0,1])
    time=fig.add_subplot(grid[1,1])
    fig.text(.035,.92,"Predicting critical chains",size=23,weight="bold")
    fig.text(.035,.87,"Held-out simulations   /   72 independent synthetic DAGs   /   288 configurations",size=11)
    for j,(layer,color) in enumerate(zip(LAYERS,COLORS)):
        shift=.14 if j else -.14
        fig.text(.66+j*.16,.925,["●   General   40 DAGs","●   Sync   32 DAGs"][j],color=color,weight="bold")
        for i,a in enumerate(("full","peft","serial","guard6","fast","suffix7","zero7","no_guard","no_slot","local")):
            r=effects[layer,a,"chain_stop"]
            lo,hi=[100*(1-1/float(r[k])) for k in ("adjlo","adjhi")]
            x=100*float(r["reduction"])
            ax.plot([lo,hi],[i+shift]*2,color=color,lw=2)
            ax.scatter([x],[i+shift],s=34,color=color,zorder=3)
        for i,a in enumerate(("full","fast","suffix7","zero7")):
            x=100*float(effects[layer,a,"chain_stop"]["max_loss"])
            loss.barh(i+shift,x,.25,color=color)
            loss.text(max(0,x)+.25,i+shift,f"{x:+.1f}%",va="center",color=color,size=9,
                      bbox={"facecolor":"white","edgecolor":"none","pad":.35})
        for i,a in enumerate(("chain_all","suffix7","zero_stop","fast")):
            x=float(times[layer,a,"chain_stop"]["ratio"])
            time.barh(i+shift,x,.25,color=color)
            time.text(x+.04,i+shift,f"{x:.2f}×",va="center",color=color,size=9,
                      bbox={"facecolor":"white","edgecolor":"none","pad":.35})
    for axis,title,labels,xlabel,line in [
        (ax,"A    Simulated makespan",["Full","PEFT (adapted)","Single processor","8.10 guard6","8.11 fast",
          "8.12 suffix7","Zero margin","Without guard","Without slot edges","Local arrivals"],
         "Reduction vs reference (%)    ·    higher is better",0),
        (loss,"B    Worst observed change",["Full","8.11 fast","8.12 suffix7","Zero margin"],"Maximum increase in makespan (%)",0),
        (time,"C    Planning time",["Complete","8.12 suffix7","Pruned zero","8.11 fast"],"Reference / chain_stop    ·    higher is better",1)]:
        axis.set_title(title,loc="left",weight="bold",fontsize=13,pad=10)
        axis.set_yticks(range(len(labels)),labels=labels)
        axis.tick_params(axis="y",length=0,pad=7)
        axis.invert_yaxis()
        axis.set_axisbelow(True)
        axis.grid(axis="x",color="#e4e9ee",lw=.7)
        axis.axvline(line,color="#526478",ls="--",lw=.9)
        axis.set_xlabel(xlabel,labelpad=7)
    loss.set_xlim(-14,13)
    loss.axvline(10,color="#b13636",ls=":",lw=1.4)
    time.set_xlim(0,time.get_xlim()[1]*1.24)
    ax.set_xlim(min(-9,ax.get_xlim()[0]),ax.get_xlim()[1])
    fig.text(.035,.065,"A   Group-weighted geometric ratios with simultaneous intervals across 20 comparisons.   "
             "B   Dotted line marks the 10% target.",size=9)
    fig.text(.035,.038,"C   Host time uses eight measurements per configuration. Complete shares the new objective. "
             "Pruned zero omits the risk term.",size=9)
    for ext in ("png","pdf"):
        fig.savefig(HERE.parents[1]/"docs"/("step813_effects."+ext),dpi=150)


if __name__=="__main__":
    draw()
