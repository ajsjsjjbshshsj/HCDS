"""Write deterministic sparse cases outside the source tree."""

from pathlib import Path
import sys


def chain(n, arrival):
    edges = "".join(f"{u} {u+1} 1\n" for u in range(1, n))
    return f"1 1 1\n400\n{arrival} 1\n1 {n} {n-1}\n" + "10000 " * n + "\n" + edges


def graphs(count, n, fork=False):
    edges = [(u, v) for v in range(2, n + 1) for u in range(1, 2 if fork else v)]
    header = f"{count} 64 128\n" + "2000000 " * 64 + f"\n0 {count}\n"
    graph = f"{n} {len(edges)}\n" + "1 " * n + "\n"
    graph += "".join(f"{u} {v} 2\n" for u, v in edges)
    return header + "".join(f"{i} {graph}" for i in range(1, count + 1))


def main(folder):
    folder.mkdir(parents=True, exist_ok=True)
    cases = {
        "long": chain(400, 0),
        "late": chain(350, 500000),
        "idle": "1 1 1\n1\n500000 1\n1 2 1\n1 1\n1 2 1\n",
        "wide": graphs(64, 500, fork=True),
        "many": graphs(2000, 16),
        "dense": graphs(711, 45),
    }
    for name, data in cases.items():
        (folder / f"{name}.in").write_text(data, encoding="ascii")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
