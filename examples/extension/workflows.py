"""Offline reconstruction of the independent Cycles and PyPSA-Eur source groups."""
import argparse
import csv
from decimal import Decimal
import gzip
from io import StringIO
import json
from pathlib import Path
import sys

EXAMPLES = Path(__file__).resolve().parents[1]
PUBLIC = Path(__file__).resolve().parent / "public"
sys.path.insert(0, str(EXAMPLES))
from freeze87 import graph_digest
from workflows86 import REVISION, convert, digest, require

BASE = f"https://github.com/wfcommons/WfInstances/blob/{REVISION}"
# Names and source identities were chosen before scheduling. A gzip wrapper keeps
# the archive small. Fingerprints below refer to the original *uncompressed* bytes.
SOURCES = {
    "cycles_1l1c": ("pegasus/cycles/cycles-chameleon-1l-1c-9p-001.json",
                    "1dcbb80f9680486824c25bfb7405cced90d4366bd96225256fe059e7e96cd703"),
    "cycles_2l1c": ("pegasus/cycles/cycles-chameleon-2l-1c-9p-001.json",
                    "56a4baee88e9d0bb45b6b5fc28a1e26ce4becde1bb5a04b2df0ddf18803995fc"),
    "cycles_1l2c": ("pegasus/cycles/cycles-chameleon-1l-2c-9p-001.json",
                    "821efe0ebde60334df09d5d5d43fa0dcd4ccaed2c33e59e585305b34bf21ee3c"),
    "cycles_1l3c": ("pegasus/cycles/cycles-chameleon-1l-3c-9p-001.json",
                    "38fae0b74f9e324428feb8d9ff8541aaeddca6c898eff92a36cf4a4a3e98b483"),
    "pypsa_n002": ("snakemake/PyPSA-Eur/pypsa-eur-d31-h01-c005-n002.json",
                   "eb30bccdfca3932bdc3b6f6e69f8ea787fd8010bcf3a43c30439d005fd3aefee"),
    "pypsa_n004": ("snakemake/PyPSA-Eur/pypsa-eur-d31-h01-c005-n004.json",
                   "cb49ceee6f7f6cd7a338d701b42f123c30230fb5bd912eaa65946b2a19503e22"),
    "pypsa_n012": ("snakemake/PyPSA-Eur/pypsa-eur-d31-h01-c005-n012.json",
                   "42eaea1d5b0fefab4b784c372b4d0b591604ccc8b9408aaa14cf40c0b991daf0"),
    "pypsa_n032": ("snakemake/PyPSA-Eur/pypsa-eur-d31-h01-c005-n032.json",
                   "510af74008dfeadb48c285e131c52ac1fb634c6f52f7c4641759b65576a27bab"),
}


def history():
    with (EXAMPLES / "step87/history.csv").open(newline="", encoding="ascii") as f:
        old = list(csv.DictReader(f))
    with (EXAMPLES / "step87/manifest.csv").open(newline="", encoding="ascii") as f:
        held = list(csv.DictReader(f))
    require(len(old) == 1384 and len(held) == 184, "incomplete historical catalog")
    prior = []
    for step, count in (("step86", 4), ("step87", 7)):
        with (EXAMPLES / step / "public/manifest.csv").open(newline="", encoding="ascii") as f:
            traces = list(csv.DictReader(f))
        require(len(traces) == count, "incomplete historical source catalog")
        prior.extend(traces)
    return prior, {r["shape_sha256"] for r in old + held}


def check_groups(rows, prior, shapes):
    """Unlike source IDs, a numbered edge set also spans synthetic inputs."""
    require({r["family"] for r in rows}.isdisjoint(r["family"] for r in prior),
            "application family already used")
    for field in ("id", "source", "source_sha256", "dag_sha256", "shape_sha256",
                  "numbered_shape_sha256"):
        seen = set(shapes) if field == "numbered_shape_sha256" else {r[field] for r in prior}
        for r in rows:
            require(r[field] and r[field] not in seen, f"reused {field} in {r['id']}")
            seen.add(r[field])


def artifacts(upstream):
    records = []
    files = {"index.txt": ("\n".join(SOURCES) + "\n").encode("ascii")}
    for key, (path, expected) in SOURCES.items():
        raw = gzip.decompress((upstream / (Path(path).name + ".gz")).read_bytes())
        require(digest(raw) == expected, f"modified upstream source {key}")
        trace = json.loads(raw, parse_float=Decimal)
        data, stats = convert(trace)
        edges = [tuple(map(int, line.split())) for line in data.splitlines()[1 + stats["tasks"]:]]
        require(0 < stats["tasks"] <= 500 and edges and all(b < 2**53 for u, v, b in edges),
                "DAG outside study limits")
        numbered = graph_digest(stats["tasks"], [(u, v) for u, v, b in edges])
        system = trace["runtimeSystem"]
        records.append(dict(id=key, family=key.split("_")[0], split="holdout", name=trace["name"],
                            created=trace["createdAt"], source=f"{BASE}/{path}", schema=trace["schemaVersion"],
                            runtime_system=system["name"], version=system["version"], license="LGPL-3.0",
                            source_sha256=expected, numbered_shape_sha256=numbered, **stats))
        files[f"{key}.txt"] = data
    check_groups(records, *history())
    buf = StringIO()
    writer = csv.DictWriter(buf, fieldnames=list(records[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(records)
    files["manifest.csv"] = buf.getvalue().encode("ascii")
    return files


def verify(directory=PUBLIC):
    for license_name in ("COPYING", "LICENSE"):
        reference = EXAMPLES / "step87/public/upstream" / license_name
        require((directory / "upstream" / license_name).read_bytes() == reference.read_bytes(),
                f"changed license file {license_name}")
    for name, data in artifacts(directory / "upstream").items():
        require((directory / name).read_bytes().replace(b"\r\n", b"\n") == data,
                f"changed conversion {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="new derived file directory, default verifies the archive")
    args = parser.parse_args()
    if args.output is None:
        verify()
    else:
        files = artifacts(PUBLIC / "upstream")
        args.output.mkdir(parents=True, exist_ok=False)
        for name, data in files.items():
            (args.output / name).write_bytes(data)
    print("validated", len(SOURCES), "independent source groups from WfInstances", REVISION)
