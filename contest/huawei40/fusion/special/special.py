"""HW40 A-F regressions, stress cases and independent interval replay (Linux)."""
import argparse
import csv
import ctypes
from collections import Counter, defaultdict
from contextlib import nullcontext
from dataclasses import dataclass
import fcntl
import hashlib
from pathlib import Path
from random import Random
import re
import signal
import subprocess
import sys
import tempfile
import time


@dataclass
class Instance:
    tag: str
    caps: list
    slots: int
    jobs: list
    seed: int = 0

    @property
    def last(self):
        return self.jobs[-1][0]

    @property
    def nodes(self):
        return sum(len(d) for _, d, _ in self.jobs)

    @property
    def deadline(self):
        return self.last + sum(sum(d) for _, d, _ in self.jobs)

    def header(self):
        return f"{len(self.jobs)} {len(self.caps)} {self.slots}\n" + " ".join(map(str, self.caps)) + "\n"

    def batches(self):
        assert 1 <= len(self.jobs) <= 2000 and 1 <= self.slots <= 128
        assert self.nodes <= 32000 and self.last <= 500000 and self.deadline <= 4000000
        assert 1 <= len(self.caps) <= 64 and 1 <= min(self.caps) <= max(self.caps) <= 2000000
        assert self.caps == sorted(self.caps, reverse=True)
        batches = defaultdict(list)
        last = 0
        for i, (a, d, edges) in enumerate(self.jobs, 1):
            assert last <= a <= self.last and 2 <= len(d) <= 500 and 1 <= len(edges) <= 1000
            assert 1 <= min(d) <= max(d) <= 10000
            assert all(1 <= u < v <= len(d) and 1 <= z <= 10000 for u, v, z in edges)
            assert {v for _, v, _ in edges} == set(range(2, len(d)+1))
            assert len({(u,v) for u,v,_ in edges}) == len(edges)
            assert sum(z for _, _, z in edges) <= self.caps[0]
            last = a
            rows = [f"{i} {len(d)} {len(edges)}", " ".join(map(str, d))]
            rows.extend(f"{u} {v} {z}" for u, v, z in edges)
            batches[a].append("\n".join(rows) + "\n")
        return {t: f"{t} {len(group)}\n" + "".join(group) for t, group in batches.items()}


def graph(rng, n, arrival=0, kind="dag", top=11):
    d = [rng.randint(1, top) for _ in range(n)]
    edges = []
    for v in range(2, n+1):
        parent = 1 if kind == "star" else v-1 if kind == "chain" else rng.randrange(1,v)
        edges.append((parent, v, rng.randint(1, 12)))
        if kind == "dag" and v >= 3 and rng.random() < .67:
            p = rng.randrange(1, v-1)
            edges.append((p + int(p >= parent), v, rng.randint(1, 12)))
    return arrival, d, edges


def auto(tag, jobs, seed, slots=3, k=4):
    m = max(sum(z for _, _, z in e) for _, _, e in jobs)
    return Instance(tag, [max(1,m*(k+1-g)//(k+1)) for g in range(k)], slots, jobs, seed)


def cases(group):
    if group == 'A':
        for rep in range(6):
            seed = 15937 + rep
            r = Random(seed)
            jobs = [graph(r, r.randint(9,20), i//4*(rep%3)*8, "tree" if rep % 2 else "dag")
                    for i in range(48 if rep < 3 else 160)]
            c = auto(f"A-{rep}-x1", jobs, seed, slots=1+(rep%3), k=1 if rep==0 else 4)
            yield c
            scaled = [(a,d,[(u,v,z*250) for u,v,z in edges]) for a,d,edges in jobs]
            yield Instance(c.tag+"-scaled250",[m*250 for m in c.caps],c.slots,scaled,seed)
    if group == 'B':
        jobs = [(0,[1,150,99],[(1,2,39),(1,3,1)]),
                (1,[1,1],[(1,2,61)]),
                (100,[2,1],[(1,2,1)])]
        yield Instance("B-copy-online",[100,60],2,jobs)
        yield Instance("B-copy-offline",[100,60],2,jobs[:2])
    if group == 'C':
        # 21,301 preceding nodes, then 417 nodes. A floor of 23 rounds between
        # chains makes even their full serial duration shorter than the gap.
        seed = 66017
        r = Random(seed)
        history = [graph(r,20+int(i==0),i*23,"chain",1) for i in range(1065)]
        final = [graph(r,20 if i<20 else 17) for i in range(21)]
        arrival = 1065*23
        both = history + [(arrival,d,e) for _,d,e in final]
        hist = auto("C-history21718",both,seed)
        assert hist.nodes == 21718
        yield hist
        yield Instance("C-only417",hist.caps,hist.slots,final,seed)
    if group == 'D':
        seed = 33547
        r = Random(seed)
        template = [graph(r,16,0,"tree" if i%2 else "dag",2) for i in range(20)]
        gap = sum(sum(d) for _,d,_ in template) + 5
        repeated = [(i*gap,d,e) for i in range(48) for _,d,e in template]
        yield auto("D-repeated48",repeated,seed)
    if group == 'E':
        seed = 73847
        r = Random(seed)
        jobs = [graph(r,18,i//12*20,"tree" if i%3 else "dag") for i in range(264)]
        yield auto("E-stream",jobs,seed,slots=4)
        yield auto("E-last",[(0,d,e) for _,d,e in jobs],seed,slots=4)
    if group == 'F':
        for middle, count, size in [(3000,100,30),(5000,100,50),(12000,240,50)]:
            seed = 27809 + middle
            r = Random(seed)
            raw = [graph(r,size+int(i==count-1)) for i in range(count)]
            _,d,e = raw[-1]
            common = auto("F",raw,seed,slots=4,k=8)
            for off in [-1,0,1]:
                n = size+off
                jobs = raw[:-1]+[(0,d[:n],[(u,v,z) for u,v,z in e if v<=n])]
                yield Instance(f"F-{middle+off}",common.caps,common.slots,jobs,seed)
    if group == 'X':
        seed = 37783
        r = Random(seed)
        mixed = []
        for i in range(2000):
            a,d,e = graph(r,16,2*i,"dag" if i%3==0 else "tree",3)
            if i%137 == 0:
                d[4] = 10000
            mixed.append((a,d,e))
        yield auto("X-2000-32000",mixed,seed,slots=6,k=8)
        stars = [graph(r,500,0,"star",5) for _ in range(64)]
        yield Instance("X-wide64x128",[2000000]+[max(1,800//i) for i in range(1,64)],128,stars,seed)
        chain = [graph(r,500,0,"chain",2) for _ in range(16)]
        yield auto("X-chains500",chain,seed,slots=2,k=1)
        dense = []
        for i in range(32):
            edges = [(v-j,v,1) for v in range(2,501) for j in (1,2) if v>j]
            edges.extend([(1,4,1),(1,5,1),(1,6,1)])
            dense.append((i//4*20,[r.randint(1,8) for _ in range(500)],edges))
        yield Instance("X-join1000",[1000,100,10,1],4,dense,seed)
        yield Instance("X-int64",[1],1,[(0,[999,1001],[(1,2,1)]) for _ in range(2000)])
    if group == 'I':
        yield Instance("I-idle500k",[2],1,[(a,[1,1],[(1,2,1)]) for a in (0,500000)])


def replay(c, trace):
    # The judge records commitments by reply round. Reusing a key therefore
    # catches attempts to change a previous launch as well as duplicates.
    deadlines = c.deadline
    remaining = c.nodes
    schedule = {}
    prefix = 0
    for t, line in enumerate(trace):
        assert remaining > 0 and t < deadlines
        count = int(line)
        assert 0 <= count <= remaining
        for _ in range(count):
            i,v,s,g = map(int,next(trace).split())
            assert 1 <= i <= len(c.jobs) and 1 <= g <= len(c.caps) and (i,v) not in schedule
            arrival,d,_ = c.jobs[i-1]
            assert arrival <= t < s <= deadlines and 1 <= v <= len(d)
            schedule[i,v] = (s,s+d[v-1],g)
            prefix += int(t < c.last)
        remaining -= count
    assert remaining == 0
    # Count half-open occupancy intervals. A transfer consumes the source
    # through S(v), so its earliest possible reuse is S(v)+1.
    memory = defaultdict(Counter)
    busy = defaultdict(Counter)
    cross = 0
    latency, finish, wait = [], [], []
    by_batch = defaultdict(list)
    for i,(a,d,e) in enumerate(c.jobs,1):
        end = 0
        for v in range(1,len(d)+1):
            s,t,g = schedule[i,v]
            busy[g][s] += 1
            busy[g][t] -= 1
            end = max(end,t-1)
        latency.append(end-a)
        finish.append(end)
        wait.append(schedule[i,1][0]-a)
        by_batch[a].append((end-a,schedule[i,1][0]-a))
        for u,v,z in e:
            s,t,g = schedule[i,u]
            h,j,k = schedule[i,v]
            assert t <= h
            memory[g][s] += z
            if g == k:
                memory[g][j] -= z
            else:
                cross += 1
                memory[g][h+1] -= z
                memory[k][h] += z
                memory[k][j] -= z
    peaks, concurrency = [], []
    for g,limit in enumerate(c.caps,1):
        for events,maximum,record in ((memory[g],limit,peaks),(busy[g],c.slots,concurrency)):
            used = peak = 0
            for instant in sorted(events):
                used += events[instant]
                peak = max(used,peak)
                assert 0 <= used <= maximum, (c.tag,instant,g,used,maximum)
            assert used == 0
            record.append(peak)
    spans = []
    for t,rows in by_batch.items():
        d,f = zip(*rows)
        spans.append(dict(arrival=t,batch_D=sum(d),batch_duration=max(d),
                          batch_F=max(f),relative_V=sum(d)+max(d)+max(f)))
    if c.tag.startswith("D-"):
        assert all(a['arrival']+a['batch_duration']<=b['arrival'] for a,b in zip(spans,spans[1:]))
    summary = dict(V=sum(latency)+max(finish)+max(wait),D=sum(latency),C=max(finish),F=max(wait),
                   prefix=prefix,remaining=c.nodes-prefix,cross=cross,peak_gpu=max(peaks),
                   completed_by_last=sum(t<=c.last for t in finish),V_last_group=spans[-1]['relative_V'],
                   second_started=schedule[2,1][0])
    return summary, spans, peaks, concurrency


def profile_batches(c, program, folder):
    # A second, round-synchronous run only for D. Sample the *child's* CPU
    # clock at each arrival. Clock calls after exit are avoided for the tail.
    batches = c.batches()
    starts = {}
    def abort(*_):
        raise TimeoutError('profile timed out')
    old = signal.signal(signal.SIGALRM,abort)
    signal.alarm(20)
    p = subprocess.Popen([program],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    try:
        clock_id = ctypes.c_int()
        rc = ctypes.CDLL(None).clock_getcpuclockid(p.pid,ctypes.byref(clock_id))
        if rc:
            raise OSError(rc,'clock_getcpuclockid')
        cid = clock_id.value
        payload = c.header()
        path = folder/'profile.log'
        with path.open('wb') as w:
            for t in range(c.last+1):
                if t in batches:
                    starts[t]=time.clock_gettime_ns(cid)
                p.stdin.write((payload + batches.get(t,f"{t} 0\n")).encode())
                payload = ''
                p.stdin.flush()
                line = p.stdout.readline()
                w.write(line)
                for _ in range(int(line)):
                    w.write(p.stdout.readline())
            p.stdin.close()
            w.write(p.stdout.read())
            assert p.wait(2)==0
    finally:
        signal.alarm(0)
        signal.signal(signal.SIGALRM,old)
        if p.poll() is None:
            p.kill()
            p.wait()
    with path.open() as stream:
        _,spans,_,_ = replay(c,stream)
    for a,b in zip(spans,spans[1:]):
        a["cpu_us"] = (starts[b["arrival"]]-starts[a["arrival"]])/1000
    return spans


def run(c, program, args, folder):
    with tempfile.TemporaryDirectory(dir=folder) as temp:
        root = Path(temp)
        source, trace = root/'input', root/'trace'
        source.write_text(c.header()+''.join(c.batches().values()))
        affinity = ['--single-cpu'] if args.single_cpu else []
        cmd = [sys.executable,'-B',args.contest/'run.py','--measure',*affinity,'--timeout',str(args.timeout),
               '--save',trace,args.judge,source,program]
        proc = subprocess.run(cmd,capture_output=True,timeout=args.timeout+6,text=True)
        if proc.returncode or not proc.stdout.startswith('VALID '):
            raise ValueError((proc.stdout+' '+proc.stderr).strip())
        with trace.open() as stream:
            result, spans, peaks, counts = replay(c,stream)
        q = dict(re.findall(r'(\w+)=([0-9.]+)',proc.stdout+' '+proc.stderr))
        for k,key in [('V','V'),('D','sum_D'),('C','max_C'),('F','max_F')]:
            assert result[k]==int(q[key]),(k,result[k],q[key])
        assert peaks==[int(m) for m in re.findall('peak_memory=(\\d+)',proc.stdout)]
        assert counts==[int(m) for m in re.findall('peak_concurrency=(\\d+)',proc.stdout)]
        base = int(q.get('V_literal',0))
        result.update(cpu_s=q['cpu_s'],user_s=q['user_s'],system_s=q['system_s'],rss_kib=q['rss_kib'],
                      over_1s=int(float(q['cpu_s'])>1),base=base or '',safe=q['V_safe'],
                      score=max(0,2-result['V']/base) if base else '',
                      sha256=hashlib.sha256(trace.read_bytes()).hexdigest())
        if not c.tag.startswith("D-"):
            return result,[]
        records = [dict(source="judge",index=i+1,**row) for i,row in enumerate(spans)]
        if args.profile:
            timed=profile_batches(c, program, root)
            records.extend(dict(source="profile",index=i+1,**row) for i,row in enumerate(timed))
        return result,records


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--contest',type=Path,default=Path('/mnt/f/HCDS-huawei40/contest/huawei40'))
    p.add_argument('--judge',type=Path,required=True)
    p.add_argument('--solver',action='append',required=True,help='name=/path/to/binary')
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--suite',default="ALL",help='A-F, X for extremes, I for 500k empty rounds. ALL=ABCDEFX.')
    p.add_argument('--filter',default='',help='further filter cases by regex')
    p.add_argument('--repeats',type=int,default=1)
    p.add_argument('--profile',action='store_true',help='additional D measurement with child CPU clock')
    p.add_argument('--single-cpu',action='store_true',help='diagnostic only, pin both sides of the pipe via run.py')
    p.add_argument('--timeout',type=float,default=16)
    p.add_argument('--lock',type=Path,default=Path(__file__).resolve().parents[1]/'bench/.build/timing.lock')
    args = p.parse_args()
    if not __debug__ or not sys.platform.startswith('linux'):
        p.error('Use Linux with assertions enabled')
    if args.profile and args.single_cpu:
        p.error('The optional second D run is only calibrated for the default affinity.')
    args.judge = args.judge.resolve(strict=True)
    versions = [(s.split('=',1)[0],Path(s.split('=',1)[1]).resolve(strict=True)) for s in args.solver]
    groups = 'ABCDEFX' if args.suite=='ALL' else args.suite
    if not set(groups)<=set('ABCDEFXI') or args.repeats < 1:
        p.error('invalid suite or repeat count')
    cols = ('tag mode trial seed n nodes last k slots V D C F cpu_s user_s system_s rss_kib '
            'over_1s base safe score prefix remaining cross peak_gpu completed_by_last '
            'V_last_group second_started sha256 error').split()
    bcols = 'mode trial source index arrival batch_D batch_duration batch_F relative_V cpu_us'.split()
    failed = 0
    total = 0
    lock = args.lock.open('rb') if args.lock.exists() else nullcontext()
    with lock as handle, tempfile.TemporaryDirectory() as temp, args.out.open('x',newline='') as csvfile:
        if handle:
            fcntl.flock(handle,fcntl.LOCK_EX)
        with args.out.with_suffix('.batches.csv').open('x',newline='') as bfile:
            w=csv.DictWriter(csvfile,cols)
            b=csv.DictWriter(bfile,bcols)
            w.writeheader()
            b.writeheader()
            for group in groups:
                for c in cases(group):
                    if not re.search(args.filter,c.tag):
                        continue
                    for trial in range(args.repeats):
                        offset=(trial+groups.index(group))%len(versions)
                        for mode,program in versions[offset:]+versions[:offset]:
                            total += 1
                            fields = dict(tag=c.tag,mode=mode,trial=trial+1,seed=c.seed,n=len(c.jobs),
                                          nodes=c.nodes,last=c.last,k=len(c.caps),slots=c.slots)
                            try:
                                measured,spans=run(c,program,args,Path(temp))
                                fields.update(measured)
                                for row in spans:
                                    b.writerow(dict(mode=mode,trial=trial+1,**row))
                                bfile.flush()
                            except Exception as exc:
                                failed += 1
                                fields['error']=repr(exc)[:450]
                            w.writerow(fields)
                            csvfile.flush()
                            print(c.tag,mode,trial+1,fields.get('V'),fields.get('cpu_s'),
                                  fields.get('error',''),flush=True)
    if failed or not total:
        raise SystemExit(f"{failed} failure(s), {total} tests")
    print(total,'passed')


if __name__=='__main__':
    main()
