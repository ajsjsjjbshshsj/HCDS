"""Convert pinned WfCommons Pegasus executions into the Step 8.6 public DAG inputs."""
import argparse
import csv
from decimal import Decimal
from graphlib import CycleError, TopologicalSorter
import hashlib
from io import StringIO
import json
from pathlib import Path

PUBLIC = Path(__file__).resolve().parent / "step86" / "public"
REVISION = "9a553f86520289f865b9d35fc64d497a414524c6"
BASE = f"https://github.com/wfcommons/WfInstances/blob/{REVISION}/pegasus"
# IDs must not depend on the non-unique workflow name in the source trace.
SOURCES = {
    "montage_dss05": ("montage-chameleon-dss-05d-001.json",
                      "3eeeddf2589bf232f9f5d4202a7878871042169d39638de0be742ca19980ea1f"),
    "montage_2mass005": ("montage-chameleon-2mass-005d-001.json",
                         "ce48aaae97f9ac253d6df48d0da86a244cb40bcff02229e30c10af0db72629fa"),
    "seismology_100p": ("seismology-chameleon-100p-001.json",
                        "03266a6c007b8e7f8d40a08371e8bf0634c0d8cde8a701364196d5f5b937f3a7"),
    "seismology_200p": ("seismology-chameleon-200p-001.json",
                        "d344c7e29160a635921004cfe980fed1e130cc1b4e27773df57cca3d4a45ba75"),
}
REFERENCE_MI_PER_S = 1000
MAX_MB = 100_000


def require(ok, message):
    if not ok:
        raise ValueError(message)


def keyed(items, label):
    require(isinstance(items, list), f"invalid {label} list")
    result = {}
    for item in items:
        key = item.get("id") if isinstance(item, dict) else None
        require(isinstance(key, str) and key and key not in result, f"invalid or duplicate {label} id {key}")
        result[key] = item
    return result


def identifiers(task, name, domain):
    values = task.get(name)
    require(isinstance(values, list) and all(isinstance(v, str) and v in domain for v in values),
            f"missing or unknown {name} for {task['id']}")
    require(len(values) == len(set(values)), f"duplicate {name} for {task['id']}")
    return set(values)


def positive(value, label):
    require(type(value) in (int, Decimal, float), f"invalid {label}")
    number = Decimal(str(value))
    require(number.is_finite() and number > 0, f"invalid {label}")
    return number


def digest(data):
    return hashlib.sha256(data).hexdigest()


def convert(document):
    """Use the specification's stable order for task numbers. The graph need not be sorted."""
    require(document.get("schemaVersion") == "1.6", "expected WfFormat 1.6")
    workflow = document["workflow"]
    spec = workflow["specification"]
    tasks = keyed(spec["tasks"], "task")
    measured = keyed(workflow["execution"]["tasks"], "execution")
    require(tasks and measured.keys() == tasks.keys(), "execution/task IDs differ")
    files = keyed(spec["files"], "file")
    sizes = {f: item.get("sizeInBytes") for f, item in files.items()}
    require(all(type(v) is int and 0 <= v <= 2**53 for v in sizes.values()), "invalid file size in bytes")
    ids = {task: i for i, task in enumerate(tasks)}
    inputs, parents, producer = {}, {}, {}
    children = set()
    workloads, memories = [], []
    missing = 0
    for task, item in tasks.items():
        record = measured[task]
        seconds = positive(record.get("runtimeInSeconds"), f"runtime of {task}")
        workload = seconds * REFERENCE_MI_PER_S
        require(0 < float(workload) < float("inf"), f"invalid workload of {task}")
        workloads.append(workload)
        if "memoryInBytes" in record:
            memory = positive(record["memoryInBytes"], f"memory of {task}") / 1_000_000
            require(0 < float(memory) <= MAX_MB, f"memory outside development range for {task}")
        else:
            # Machine RAM is not task memory. Mark each imputation in the summary.
            memory = Decimal(1)
            missing += 1
        memories.append(memory)
        inputs[task] = identifiers(item, "inputFiles", files)
        parents[task] = identifiers(item, "parents", tasks)
        children.update((task, child) for child in identifiers(item, "children", tasks))
        for f in identifiers(item, "outputFiles", files):
            require(f not in producer, f"ambiguous file producer for {f}")
            producer[f] = task
    require(children == {(s, t) for t, preds in parents.items() for s in preds},
            "parents and children disagree")
    try:
        tuple(TopologicalSorter(parents).static_order())
    except CycleError as exc:
        raise ValueError("cycle in public workflow") from exc

    # Retain all declared dependencies, even if a parent sends no data.
    edges = {(ids[u], ids[v]): 0 for u, v in children}
    shared, external = set(), set()
    consumption = 0
    for task, names in inputs.items():
        for f in names:
            if f not in producer:
                external.add(f)
                continue
            src = producer[f]
            require(src in parents[task], f"missing declared dependency for {f}")
            edges[ids[src], ids[task]] += sizes[f]
            shared.add(f)
            consumption += 1
    require(all(b <= 2**53 for b in edges.values()), "edge bytes outside exact range")
    lines = [f"{len(ids)} {len(edges)}"]
    lines.extend(f"{w.normalize():f} {m.normalize():f}" for w, m in zip(workloads, memories))
    lines.extend(f"{s} {t} {edges[s, t]}" for s, t in sorted(edges))
    data = ("\n".join(lines) + "\n").encode("ascii")
    shape = [len(ids), sorted(edges)]
    summary = dict(tasks=len(ids), edges=len(edges), max_indegree=max(map(len, parents.values())),
                   files=len(files), external_files=len(external), transferred_files=len(shared),
                   file_deliveries=consumption, unique_bytes=sum(sizes[f] for f in shared),
                   edge_bytes=sum(edges.values()), zero_edges=sum(b == 0 for b in edges.values()),
                   reference_mi_per_s=REFERENCE_MI_PER_S, total_mi=f"{sum(workloads).normalize():f}",
                   memory_imputed=missing, max_mb=f"{max(memories).normalize():f}",
                   shape_sha256=digest(json.dumps(shape, separators=(",", ":")).encode("ascii")),
                   dag_sha256=digest(data))
    return data, summary


def artifacts(upstream):
    contents = {"index.txt": ("\n".join(SOURCES) + "\n").encode("ascii")}
    rows = []
    for label, (filename, expected) in SOURCES.items():
        raw = (upstream / filename).read_bytes()
        require(digest(raw) == expected, f"modified upstream trace {filename}")
        trace = json.loads(raw, parse_float=Decimal)
        data, summary = convert(trace)
        contents[f"{label}.txt"] = data
        family = label.split("_")[0]
        rows.append(dict(id=label, split="development", family=family, name=trace["name"],
                         created=trace["createdAt"], source=f"{BASE}/{family}/{filename}",
                         schema=trace["schemaVersion"], license="LGPL-3.0", source_sha256=expected,
                         **summary))
    require(len({r["dag_sha256"] for r in rows}) == len(rows), "duplicate converted DAG")
    buf = StringIO()
    writer = csv.DictWriter(buf, fieldnames=list(rows[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    contents["manifest.csv"] = buf.getvalue().encode("ascii")
    return contents


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="new directory, otherwise verify committed inputs")
    args = parser.parse_args()
    files = artifacts(PUBLIC / "upstream")
    if args.output is not None:
        args.output.mkdir(parents=True, exist_ok=False)
    for filename, content in files.items():
        if args.output is not None:
            (args.output / filename).write_bytes(content)
        else:
            require((PUBLIC / filename).read_bytes().replace(b"\r\n", b"\n") == content,
                    f"converted file changed: {filename}")
    print("validated", len(SOURCES), "development traces from WfInstances", REVISION)


if __name__ == "__main__":
    main()
