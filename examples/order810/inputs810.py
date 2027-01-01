"""Rebuild twelve previously unused WfInstances inputs offline."""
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
    rows = [r for f in ("step87/history.csv","step87/manifest.csv","extension/manifest.csv","placement89/manifest.csv")
            for r in read(EX/f)]
    require(len(rows)==2314, "missing previous inputs")
    return {r["shape_sha256"] for r in rows}


def rebuild(write=False):
    p = HERE/"public"
    choices = json.loads((p/"sources.json").read_bytes())
    seen = history()
    old = [r for f in ("step86","step87","extension","placement89") for r in read(EX/f/"public/manifest.csv")]
    require(len(choices)==12 and len(old)==34, "source coverage")
    rows = []
    files = {"index.txt":("\n".join(choices)+"\n").encode("ascii")}
    for key, (path, checksum) in choices.items():
        raw = gzip.decompress((p/"upstream"/(Path(path).name+".gz")).read_bytes())
        require(digest(raw)==checksum,"damaged upstream source")
        fam = key.split("_")[0]
        url = f"https://github.com/wfcommons/WfInstances/blob/{REVISION}/{path}"
        require(all(fam!=r["family"] and url!=r["source"] and checksum!=r["source_sha256"]
                    for r in old), "previous source")
        data,m = convert(json.loads(raw,parse_float=Decimal))
        shape = graph_digest(m["tasks"],[tuple(map(int,line.split()[:2]))
                             for line in data.splitlines()[1+m["tasks"]:]])
        require(shape not in seen, "reused public DAG")
        seen.add(shape)
        rows.append(dict(id=key,family=fam,source=url,source_sha256=checksum,
                         numbered_shape_sha256=shape,**m))
        files[key+".txt"]=data
    files["manifest.csv"]=csv_bytes(rows)
    for name,data in files.items():
        if write:
            with (p/name).open("xb") as out:
                out.write(data)
        require((p/name).read_bytes().replace(b"\r\n",b"\n")==data,"changed "+name)
    return rows


if __name__=="__main__":
    print("validated sources",len(rebuild("--init" in sys.argv)))
