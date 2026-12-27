"""Bundle only the C++ solver and its dependencies in a reproducible ZIP."""

from pathlib import Path
import sys
import zipfile


def package(destination: Path, stage="p0"):
    src = Path(__file__).resolve().parent / "src"
    units = ["problem.hpp"] + ([] if stage in ("fast", "wire") else ["problem.cpp"]) + {
        "wire": ["balanced.hpp", "balanced.cpp", "wire_submission.cpp"],
        "fast": ["balanced.hpp", "balanced.cpp", "fast_submission.cpp"],
        "p0": ["baseline.hpp", "baseline.cpp", "solver.cpp"],
        "p1-1": ["balanced.hpp", "balanced.cpp", "live.hpp", "submission.cpp"],
        "p2": ["balanced.hpp", "balanced.cpp", "live.hpp", "path_bound.hpp",
               "p2.hpp", "p2.cpp", "p2_submission.cpp"],
        "p3": ["balanced.hpp", "balanced.cpp", "live.hpp", "path_bound.hpp",
               "p2.hpp", "p2.cpp", "p3.hpp", "p3.cpp", "p3_submission.cpp"],
    }[stage]
    lines = []
    if stage in ("p1-1", "p2", "p3", "fast", "wire"):
        # Some contest builds do not pass an optimization flag.
        lines.extend(["#if defined(__GNUC__) && !defined(__clang__)",
                      '#pragma GCC optimize("O3")', "#endif", ""])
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
        entry = zipfile.ZipInfo("Solution.cpp")
        if stage in ("fast", "wire"):
            # Explicit, reproducible metadata for a readable regular source file.
            entry.date_time = (2026, 12, 27, 0, 0, 0)
            entry.external_attr = 0o100644 << 16
        archive.writestr(entry, data, zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    package(Path(sys.argv[1]), *sys.argv[2:])
