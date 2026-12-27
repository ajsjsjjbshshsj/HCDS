"""A second independent seed set for the joint experiment. Linux, Python >= 3.10."""
import argparse
import csv
import fcntl
import shutil
import sys
import tempfile
from pathlib import Path
from hashlib import sha256

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'fusion' / 'bench'))
from compare import run_one
from native import CACHE, CONTEST, prepare
from workloads import suite_modules, FAMILIES, generated, encode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--solver", action="append", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    if not __debug__:
        parser.error("Do not disable Python assertions")
    CACHE.mkdir(parents=True, exist_ok=True)
    with (CACHE/'timing.lock').open('a') as lock, tempfile.TemporaryDirectory() as tmp, args.out.open('x',newline='') as out:
        fcntl.flock(lock,fcntl.LOCK_EX)
        folder=Path(tmp)
        shutil.copyfile(CONTEST/"run.py",folder/"live.py")
        bench,_,_=suite_modules(folder)
        runners=[]
        for entry in args.solver:
            mode,_,path=entry.partition('=')
            progs=prepare(mode,Path(path) if path else None)
            judge=progs["judge"][0]
            runners.append((mode,*progs[mode]))
        writer=None
        for i, spec in enumerate(FAMILIES):
            for j in range(2):
                seed=701900+13*i+j
                tag=f'new-{spec[0]}-{j+1}'
                case=generated(bench,seed,*spec)
                data=encode(case)
                (folder/'case.in').write_text(data)
                start=(i+j)%len(runners)
                for mode,exe,digest in runners[start:]+runners[:start]:
                    stats=run_one(folder,judge,exe,case)
                    row=dict(suite='holdout',group=spec[0],tag=tag,seed=seed,
                             last=case.jobs[-1][0],nodes=sum(len(d) for _,d,_ in case.jobs),
                             input_sha256=sha256(data.encode()).hexdigest(),mode=mode,
                             trial=1,**stats,source_sha256=digest)
                    if not writer:
                        writer=csv.DictWriter(out,fieldnames=list(row))
                        writer.writeheader()
                    writer.writerow(row)
                    out.flush()
                print("passed",tag,flush=True)


if __name__=="__main__":
    main()
