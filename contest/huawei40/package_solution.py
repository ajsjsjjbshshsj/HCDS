"""Bundle only the C++ solver and its dependencies in a reproducible ZIP."""

from pathlib import Path
import sys
import zipfile


def package(destination: Path, stage="p0"):
    src = Path(__file__).resolve().parent / "src"
    units = ["problem.hpp", "problem.cpp"] + {
        "p0": ["baseline.hpp", "baseline.cpp", "solver.cpp"],
        "p1": ["balanced.hpp", "balanced.cpp", "live.hpp", "p1.cpp"],
    }[stage]
    lines = []
    for unit in units:
        for line in (src / unit).read_text(encoding="utf-8").splitlines():
            if line == "#pragma once" or line.startswith('#include "'):
                continue
            lines.append(line)
        lines.append("")
    data = "\n".join(lines).encode("utf-8")
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "Solution.cpp").write_bytes(data)
    with zipfile.ZipFile(destination / f"huawei40-{stage}.zip", "w") as archive:
        archive.writestr(zipfile.ZipInfo("Solution.cpp"), data, zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    package(Path(sys.argv[1]), *sys.argv[2:])
