"""Freeze the placement matrix, then run in a new directory at that commit."""
import argparse
import gzip
import json
import platform
import shutil
import subprocess
from collections import Counter
from hashlib import sha256
from pathlib import Path

import sys
HERE=Path(__file__).resolve().parent
PREV=HERE.parent/"bounds815"
sys.path.insert(0,str(PREV))
import study815
from inputs811 import EX, read, csv_bytes, history, graph_digest, require

from check_replay87 import blocks, _graph

ROOT = EX.parent
LOCK = HERE/"lock.json"
CAT = HERE/"manifest.csv"
ART = ("dag.txt","design.csv","trace.txt","plans.txt","runs.csv","rounds.csv","gates.csv","passes.csv","certificates.csv","time1.csv","time2.csv")


def digest(path):
    b=path.read_bytes()
    return sha256(b if path.suffix==".gz" else b.replace(b"\r\n",b"\n")).hexdigest()


def sources():
    previous=study815.sources()
    files=[PREV/"manifest.csv",PREV/"lock.json",PREV/"archive/runs.csv.gz",
           ROOT/"docs/step816_protocol.md",ROOT/"docs/step816_algorithm.md"]
    files+=[PREV/"archive"/name for name in ("rounds.csv.gz","certificates.csv.gz","dag.txt.gz","plans.txt.gz")]
    files+=list(HERE.glob("*.cpp"))+list(HERE.glob("*.h"))
    files+=[HERE/p for p in ("CMakeLists.txt","dev816.py","development.csv","study816.py")]
    return previous | {str(f.relative_to(ROOT).as_posix()):digest(f) for f in files}


def catalog(path):
    rows=read(path/"design.csv")
    extra=[r for source in ("adaptive811","diverse812","critical813","repair814","bounds815")
           for r in read(EX/source/"manifest.csv")]
    require(len(extra)==1940,"missing history")
    prior=history() | {r["shape_sha256"] for r in extra}
    owner={}
    key=set()
    groups=Counter()
    info={r["case"]:r for r in rows}
    require(len(rows)==len(info)==416,"incomplete catalog")
    graphs=path/"dag.txt"
    if not graphs.exists():
        graphs=path/"dag.txt.gz"
    order=[]
    for name,raw in blocks(graphs):
        order.append(name)
        row=info[name]
        identity=sha256(repr([[float(x).hex() for x in item[1:]]+[item[0]] for item in raw]).encode()).hexdigest()
        tasks,edges,ps,links=_graph(raw,row)
        numbered=graph_digest(len(tasks),[(a,b) for a,b,k in edges])
        group=row["group"]
        require(numbered not in prior and owner.setdefault(numbered,group)==group,
                "duplicate graph "+name)
        require(identity not in key and all(w>0 for w,m in tasks) and links,"invalid input "+name)
        key.add(identity)
        require(any(edges.values()) and len(set(x[0] for x in ps))>1,"no communication")
        groups[row["family"],group]+=1
        row.update(shape_sha256=numbered,input_sha256=identity)
    require(all(sum(1 for v in owner.values() if v==g)==1 for _,g in groups),"split shape")
    require(order==list(info) and len(owner)==104 and
            Counter((f,n) for (f,_),n in groups.items())==
            {("general",4):40,("sync",4):32,("skew",4):24,("mixed",4):8},"design mismatch")
    return csv_bytes(rows)


def verify_lock(path=None):
    lock=json.loads(LOCK.read_bytes())
    require(lock["manifest"]==digest(CAT) and lock["sources"]==sources(),"frozen evidence changed")
    if path:
        require(catalog(path)==CAT.read_bytes().replace(b"\r\n",b"\n"),"matrix drift")


def encode(d):
    return (json.dumps(d,indent=2,sort_keys=True)+"\n").encode("ascii")


def execute(exe,mode,path):
    exe=exe.resolve()
    def invoke(phase):
        call=subprocess.run([exe,phase,path.resolve()],check=True,text=True,
                            stdout=subprocess.PIPE if phase in ("1","2") else None)
        if phase in ("1","2"):
            meta["affinity_"+phase]=call.stdout.strip()
            if platform.system()=="Windows":
                require(call.stdout.startswith("timing thread mask "),"unverified affinity")
                if phase=="2":
                    require(meta["affinity_1"]==meta["affinity_2"],"changed affinity")
    identity=digest_binary(exe)
    if mode=="run":
        verify_lock()
    path.mkdir(parents=True,exist_ok=False)
    invoke("catalog")
    if mode=="freeze":
        data=catalog(path)
        if not LOCK.exists() and not CAT.exists():
            CAT.write_bytes(data)
            LOCK.write_bytes(encode(dict(sources=sources(),manifest=digest(CAT))))
        verify_lock(path)
        print("checked 104 groups and 416 inputs")
        return
    verify_lock(path)
    meta=json.loads(LOCK.read_bytes())
    del meta["sources"]
    compiler,=exe.parent.glob("CMakeFiles/*/CMakeCXXCompiler.cmake")
    env={s:next(line.split('"')[1] for line in compiler.read_text().splitlines()
                if line.startswith("set("+s+" ")) for s in ("CMAKE_CXX_COMPILER_ID","CMAKE_CXX_COMPILER_VERSION")}
    require("CMAKE_BUILD_TYPE:STRING=Release" in (exe.parent/"CMakeCache.txt").read_text(),"need Release")
    commit=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    meta.update(commit=commit,lock=digest(LOCK),binary=identity,compiler=env,system=platform.system(),
                release=platform.release(),python=platform.python_version(),cpu=platform.processor())
    if not meta["cpu"] and meta["system"]=="Windows":
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as k:
            meta["cpu"]=winreg.QueryValueEx(k,"ProcessorNameString")[0].strip()
    for phase in ("audit","1","2"):
        print("begin",phase,flush=True)
        invoke(phase)
    require(digest_binary(exe)==identity,"executable changed")
    verify_lock(path)
    folder=path/"archive"
    folder.mkdir()
    for name in ART:
        if name=="design.csv":
            shutil.copyfile(path/name,folder/name)
        else:
            with gzip.GzipFile(str(folder/(name+".gz")),"xb",mtime=0,compresslevel=6) as dest:
                with (path/name).open("rb") as src:
                    shutil.copyfileobj(src,dest)
    meta["files"]={p.name:digest(p) for p in folder.iterdir()}
    (folder/"run.json").write_bytes(encode(meta))


def digest_binary(path):
    return sha256(path.read_bytes()).hexdigest()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode",choices=["freeze","run"])
    p.add_argument("exe",type=Path)
    p.add_argument("path",type=Path)
    a=p.parse_args()
    execute(a.exe,a.mode,a.path)
