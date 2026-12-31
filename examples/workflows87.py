"""Verify the new Pegasus source groups and rebuild their Step 8.7 holdout DAGs offline."""
import argparse
import csv
from decimal import Decimal
from io import StringIO
import json
from pathlib import Path

import workflows86 as development
from workflows86 import BASE, REVISION, convert, digest, require

PUBLIC = Path(__file__).resolve().parent / "step87" / "public"
# One execution per preselected input scale. The source identity includes its path.
SOURCES = {
    "montage_2mass01": ("montage-chameleon-2mass-01d-001.json",
                        "7f615b37a39ea359a7b33eb80dd26a0e89764343b2ed8e18109a4e6fe871c977"),
    "montage_2mass015": ("montage-chameleon-2mass-015d-001.json",
                         "4a3c38d92b80f6d98627f388899f302653b46857d8a8524372110256653e3da3"),
    "montage_dss075": ("montage-chameleon-dss-075d-001.json",
                       "4ca212dae4dd983ca28944582d0f152435b41034535d14d340accadb787b0bc3"),
    "montage_dss10": ("montage-chameleon-dss-10d-001.json",
                      "485fd0ce5c7cae88ec8ed5c22fb9197d51d49c7b3885ca119ddd57165716887d"),
    "seismology_300p": ("seismology-chameleon-300p-001.json",
                        "e489f148554840bb2567520527817fb8d397a5b06206d7329853d38bd1939828"),
    "seismology_400p": ("seismology-chameleon-400p-001.json",
                        "9b755b3b7d40502322d66748bea28a743a1f28059c022471480d66fc82a3dde2"),
    "seismology_500p": ("seismology-chameleon-500p-001.json",
                        "afa671518a24c096321ab8da17efd688f48f64b7b78d77dad06dc0cac88d30a1"),
}


def check_groups(history, rows):
    # Development contained two Montage traces with the same numbered structure.
    # Their shape must be excluded from the holdout, not rejected from history.
    require(history and all(row["split"] == "development" for row in history), "invalid history")
    require(rows and all(row["split"] == "holdout" for row in rows), "invalid split")
    for key in ("id", "source", "source_sha256", "dag_sha256", "shape_sha256"):
        seen = {row[key] for row in history}
        for row in rows:
            require(row[key] and row[key] not in seen, f"reused public {key} in {row['id']}")
            seen.add(row[key])


def artifacts(upstream):
    # Recompute exclusions from the pinned originals, independent of any edited manifest.
    old = development.artifacts(development.PUBLIC / "upstream")
    history = list(csv.DictReader(StringIO(old["manifest.csv"].decode("ascii"))))
    rows = []
    contents = {"index.txt": ("\n".join(SOURCES) + "\n").encode("ascii")}
    for label, (filename, expected) in SOURCES.items():
        raw = (upstream / filename).read_bytes()
        require(digest(raw) == expected, f"modified upstream trace {filename}")
        trace = json.loads(raw, parse_float=Decimal)
        data, summary = convert(trace)
        edges = data.splitlines()[1 + summary["tasks"]:]
        require(all(int(edge.split()[2]) < 2**53 for edge in edges), "edge outside C++ range")
        family = label.split("_")[0]
        rows.append(dict(id=label, split="holdout", family=family, name=trace["name"],
                         created=trace["createdAt"], source=f"{BASE}/{family}/{filename}",
                         schema=trace["schemaVersion"], license="LGPL-3.0", source_sha256=expected,
                         **summary))
        contents[f"{label}.txt"] = data
    check_groups(history, rows)
    buf = StringIO()
    writer = csv.DictWriter(buf, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    contents["manifest.csv"] = buf.getvalue().encode("ascii")
    return contents


def verify(directory=PUBLIC):
    files = artifacts(directory / "upstream")
    for filename, content in files.items():
        require((directory / filename).read_bytes().replace(b"\r\n", b"\n") == content,
                f"converted file changed: {filename}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="new output directory, default verifies archive")
    args = parser.parse_args()
    if args.output is None:
        verify()
    else:
        files = artifacts(PUBLIC / "upstream")
        args.output.mkdir(parents=True, exist_ok=False)
        for filename, content in files.items():
            (args.output / filename).write_bytes(content)
    print("validated", len(SOURCES), "holdout traces from WfInstances", REVISION)
