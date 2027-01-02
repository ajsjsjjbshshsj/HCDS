"""Compare an untimed audit on another build with the archived decision and event bytes."""
import argparse
import gzip
from hashlib import sha256
from pathlib import Path

from study815 import verify_lock, require
from verify815 import DATA


def checksum(stream):
    h=sha256()
    for part in iter(lambda:stream.read(262144),b""):
        h.update(part)
    return h.hexdigest()


def compare(directory,baseline=DATA):
    verify_lock(directory)
    for name in ("dag.txt","design.csv","runs.csv","rounds.csv","passes.csv","bounds.csv","certificates.csv","features.csv","plans.txt","trace.txt"):
        if name=="design.csv":
            want=(baseline/name).read_bytes().replace(b"\r\n",b"\n")
            require((directory/name).read_bytes().replace(b"\r\n",b"\n")==want,"changed design")
        else:
            with gzip.open(baseline/(name+".gz"),"rb") as src, (directory/name).open("rb") as other:
                require(checksum(src)==checksum(other),"different audit record "+name)
        print("identical",name)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("audit",type=Path)
    compare(p.parse_args().audit)
