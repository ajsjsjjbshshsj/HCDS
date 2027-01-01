"""Rebuild Nextflow metadata and sensitivity inputs offline."""
import csv
import gzip
import io
import json
import sys
from decimal import Decimal
from pathlib import Path

HERE = Path(__file__).resolve().parent
EX = HERE.parent
sys.path.insert(0,str(EX))
from workflows86 import convert, digest, REVISION, require
from freeze87 import graph_digest


def csv_bytes(rows):
    out = io.StringIO()
    w = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    return out.getvalue().encode("ascii")


def read(path):
    with path.open(encoding="ascii",newline="") as src:
        return list(csv.DictReader(src))


def history():
    rows = [r for f in ("step87/history.csv","step87/manifest.csv","extension/manifest.csv","placement89/manifest.csv","order810/manifest.csv")
            for r in read(EX/f)]
    require(len(rows)==2714, "missing previous inputs")
    return {r["shape_sha256"] for r in rows}


def rebuild(write=False):
    p = HERE/"public"
    choices = json.loads((p/"sources.json").read_bytes())
    seen = history()
    old = [r for f in ("step86","step87","extension","placement89","order810") for r in read(EX/f/"public/manifest.csv")]
    require(len(choices)==15 and len(old)==46, "source coverage")
    rows, names, files = [], [], {}
    for key, (path, checksum) in choices.items():
        raw = gzip.decompress((p/"upstream"/(Path(path).name+".gz")).read_bytes())
        require(digest(raw)==checksum,"damaged upstream source")
        fam = key.split("_")[0]
        url = f"https://github.com/wfcommons/WfInstances/blob/{REVISION}/{path}"
        require(all(fam!=r["family"] and url!=r["source"] and checksum!=r["source_sha256"]
                    for r in old), "previous source")
        obj=json.loads(raw,parse_float=Decimal)
        reason="accepted"
        try:
            convert(obj)
        except ValueError as exc:
            reason=str(exc)
            require(reason.startswith(("invalid runtime","invalid memory")),reason)
        series=obj["workflow"]["execution"]["tasks"]
        zero=sum(t["runtimeInSeconds"]==0 for t in series)
        missing=sum(t.get("memoryInBytes")==0 for t in series)
        versions=("strict",) if reason=="accepted" else ("ms1","ms10")
        for tag in versions:
            obj=json.loads(raw,parse_float=Decimal)
            for task in obj["workflow"]["execution"]["tasks"]:
                if task["runtimeInSeconds"]==0:
                    task["runtimeInSeconds"]=Decimal("0.001" if tag=="ms1" else "0.010")
                if task.get("memoryInBytes")==0:
                    del task["memoryInBytes"]
            data,m=convert(obj)
            shape=graph_digest(m["tasks"],[tuple(map(int,line.split()[:2]))
                               for line in data.splitlines()[1+m["tasks"]:]])
            if tag!="ms10":
                require(shape not in seen,"duplicate public DAG")
                seen.add(shape)
            else:
                require(rows[-1]["numbered_shape_sha256"]==shape,"changed topology")
            name=key+"_"+tag
            rows.append(dict(id=name,family=fam,version=tag,source=url,source_sha256=checksum,
                             numbered_shape_sha256=shape,strict_status=reason,
                             zero_runtime=zero,zero_memory=missing,**m))
            names.append(name)
            files[name+".txt"]=data
    files["index.txt"]=("\n".join(names)+"\n").encode("ascii")
    files["manifest.csv"]=csv_bytes(rows)
    for name,data in files.items():
        if write:
            with (p/name).open("xb") as out:
                out.write(data)
        require((p/name).read_bytes().replace(b"\r\n",b"\n")==data,"changed "+name)
    return rows


if __name__=="__main__":
    print("validated sources",len(rebuild("--init" in sys.argv)))
