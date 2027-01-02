"""Development only. Reconstruct work from 8.15 fixed switches, never from times."""
import argparse
from collections import Counter
from study816 import PREV, HERE, blocks, csv_bytes, require
from verify811 import records


def forks(edges):
    parents=Counter(v for u,v,k in edges)
    children=Counter(u for u,v,k in edges)
    return sum(parents[v]==1 and children[u]>=3 for u,v,k in edges)


def join(n,count,b,serial):
    return count*4>=n or b<=serial*0.375


def seal(hops,planned,b):
    if planned<=b+b/16:
        return False,0
    count=0
    lengths=Counter(x[:3] for x in hops)
    for count,v in enumerate(lengths.values(),1):
        if v>=2:
            return True,count
    return False,count


def development():
    prior=PREV/"archive"
    engines={"probe","probe_join","probe_seal","exact"}
    def index(t):
        return {(r["case"],r["engine"],r["round"]):r for r in records(prior,t)
                if r["engine"] in engines}
    data=index("rounds")
    proof=index("certificates")
    info={}
    for c,raw in blocks(prior/"dag.txt.gz"):
        edges=[(r[1],r[2],i) for i,r in enumerate(raw) if r[0]=="edge"]
        info[c]=(sum(r[0]=="task" for r in raw),forks(edges))
    for name,plan in blocks(prior/"plans.txt.gz"):
        c,m=name.split(".")
        n,k=info[c]
        b=float(data[c,"probe",m]["incumbent"])
        serial=float(data[c,"probe","serial"]["planned"])
        j=join(n,k,b,serial)
        partial=data[c,"probe_join" if j else "probe",m]
        reached=partial["stop"]=="0"
        hops=[tuple(r[1:5]) for r in plan if r[0]=="hop"]
        s,inspected=seal(hops,float(partial["planned"]),b) if reached else (False,0)
        key=c,("exact" if j else "probe_seal") if s else ("probe_join" if j else "probe"),m
        record=data[key]
        cert=proof[key]
        yield dict(case=c,round=m,n=n,branches=k,join=int(j),eligible_s=int(reached),seal=int(s),
                   inspected=inspected,stop=record["stop"],trials=record["trials"],
                   sweeps=cert["sweeps"],checks=cert["checks"],
                   fixed_trials=data[c,"exact",m]["trials"],fixed_sweeps=proof[c,"exact",m]["sweeps"],
                   fixed_checks=proof[c,"exact",m]["checks"])


def check(write=False):
    rows=list(development())
    require(len(rows)==2304,"development coverage")
    path=HERE/"development.csv"
    if write:
        with path.open("xb") as f:
            f.write(csv_bytes(rows))
    require(path.read_bytes().replace(b"\r\n",b"\n")==csv_bytes(rows),"changed development evidence")
    print(Counter(r["stop"] for r in rows))
    for k in ("join","eligible_s","seal","inspected","trials","fixed_trials","sweeps","fixed_sweeps",
              "checks","fixed_checks"):
        print(k,sum(int(r[k]) for r in rows))


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--init",action="store_true")
    check(p.parse_args().init)
