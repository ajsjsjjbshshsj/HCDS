"""Bundle only the C++ solver and its dependencies in a reproducible ZIP."""

from pathlib import Path
import sys
import zipfile


def package(destination: Path):
    src = Path(__file__).resolve().parent / "src"
    units = ["problem.hpp", "problem.cpp", "baseline.hpp", "baseline.cpp", "solver.cpp"]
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
    with zipfile.ZipFile(destination / "huawei40-p0.zip", "w") as archive:
        archive.writestr(zipfile.ZipInfo("Solution.cpp"), data, zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    package(Path(sys.argv[1]))
