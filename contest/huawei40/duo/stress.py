"""Stress cases for Huawei 40. Run with Python 3 on Linux alongside the Fusion benchmark."""
import argparse
import sys
import csv
from pathlib import Path
from random import Random
import fcntl
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'fusion'))
from special.special import Instance, graph, run
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'fusion' / 'bench'))
import native

def extreme():
    r=Random(4001)
    jobs=[]
    for _ in range(500):
        durations=[r.randint(10,50) for _ in range(60)]
        edges={(r.randint(max(1,v-5),v-1),v):r.randint(150,350) for v in range(2,61)}
        for _ in range(50):
            u=r.randint(1,59)
            v=r.randint(u+1,min(60,u+8))
            if (u,v) not in edges:
                edges[u,v]=r.randint(150,350)
        total=sum(edges.values())
        jobs.append((0,durations,[(u,v,max(1,s*19000//total) if total>19000 else s) for (u,v),s in edges.items()]))
    yield Instance('grok-4001',[20000]*64,64,jobs,4001)
    for n in [500,2000]:
        r=Random(749+n)
        jobs=[(0,[r.randint(1,70),r.randint(1,70)],[(1,2,100)]) for _ in range(n)]
        yield Instance('full-'+str(n),[100]*64,8,jobs,749+n)
    for shape,dt,b in [('dag',0,8),('tree',1,32),('star',0,8)]:
        r=Random(30127)
        jobs=[graph(r,64,i*dt,shape) for i in range(500)]
        m=max(sum(z for _,_,z in e) for _,_,e in jobs)
        yield Instance('64-'+shape,[m]*64,b,jobs,30127)
    jobs=[]
    for j in range(64):
        durations=([1]+list(range(65,129))+[64]*395 if j==0 else [1]+[64]*499)
        jobs.append((0,durations,[(1,i,1) for i in range(2,len(durations)+1)]))
    yield Instance('staggered-star',[1000000],64,jobs)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--timeout',type=int,default=15)
    p.add_argument('--out',required=True)
    p.add_argument('--solver',action='append',required=True)
    p.add_argument('--cases',default='')
    p.add_argument('--repeat',type=int,default=1)
    args=p.parse_args()
    args.contest=native.CONTEST
    args.profile=args.single_cpu=False
    native.CACHE.mkdir(exist_ok=True,parents=True)
    with (native.CACHE/'timing.lock').open('a') as lock,open(args.out,'x',newline='') as out:
        fcntl.flock(lock,fcntl.LOCK_EX)
        runners={}
        for entry in args.solver:
            name,_,path=entry.partition('=')
            programs=native.prepare(name,Path(path) if path else None)
            args.judge=programs['judge'][0]
            runners[name]=programs[name]
        writer=csv.DictWriter(out,('tag seed n nodes k b mode trial V D C F base score cpu_s user_s system_s rss_kib over_1s cross peak_gpu source error').split(),extrasaction='ignore')
        writer.writeheader()
        for c in extreme():
            if args.cases and c.tag not in args.cases.split(','): continue
            c.batches()
            for trial in range(1,args.repeat+1):
                for name,(exe,digest) in runners.items():
                    row=dict(tag=c.tag,seed=c.seed,n=len(c.jobs),nodes=c.nodes,k=len(c.caps),b=c.slots,mode=name,trial=trial,source=digest)
                    try:
                        result,_=run(c,exe,args,None)
                        row.update(result)
                    except ValueError as e:
                        row['error']=str(e)[:256]
                    writer.writerow(row)
                    out.flush()
                    print(c.tag,name,row.get('cpu_s'),row.get('V'),row.get('error',''),flush=True)
if __name__=='__main__':
    main()
