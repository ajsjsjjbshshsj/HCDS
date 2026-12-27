"""Bundle only the C++ solver and its dependencies in a reproducible ZIP."""

from pathlib import Path
import sys
import zipfile


def submission_lines(source: str, p4: bool):
    """Select only the non-nested HW40_P4 branches of shared translation units.

    Leave platform/compiler directives to C++. Stripping this one switch also
    keeps the previous single-file submissions byte-for-byte reproducible.
    """
    active = None
    for line in source.splitlines():
        if line == "#ifdef HW40_P4":
            if active is not None:
                raise ValueError("nested HW40_P4")
            active = p4
        elif active is not None and line == "#else":
            active = not active
        elif active is not None and line == "#endif":
            active = None
        elif active is not None and line.startswith("#if"):
            raise ValueError("nested condition in HW40_P4")
        elif active is not False:
            yield line
    if active is not None:
        raise ValueError("unterminated HW40_P4")


def package(destination: Path, stage="p0"):
    src = Path(__file__).resolve().parent / "src"
    units = ["problem.hpp"] + ([] if stage in ("fast", "wire", "p4-0") else ["problem.cpp"]) + {
        "p4-0": ["balanced.hpp", "balanced.cpp", "path_bound.hpp", "p2.hpp", "p2.cpp",
                 "p3.hpp", "p3.cpp", "p4.hpp", "wire_submission.cpp"],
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
    if stage in ("p1-1", "p2", "p3", "fast", "wire", "p4-0"):
        # Some contest builds do not pass an optimization flag.
        lines.extend(["#if defined(__GNUC__) && !defined(__clang__)",
                      '#pragma GCC optimize("O3")', "#endif", ""])
    for unit in units:
        for line in submission_lines((src / unit).read_text(encoding="utf-8"), stage == "p4-0"):
            if line == "#pragma once" or line.startswith('#include "'):
                continue
            lines.append(line)
        lines.append("")
    data = "\n".join(lines).encode("utf-8")
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "Solution.cpp").write_bytes(data)
    with zipfile.ZipFile(destination / f"huawei40-{stage}.zip", "w") as archive:
        entry = zipfile.ZipInfo("Solution.cpp")
        if stage in ("fast", "wire", "p4-0"):
            # Explicit, reproducible metadata for a readable regular source file.
            entry.date_time = (2026, 12, 27, 0, 0, 0)
            entry.external_attr = 0o100644 << 16
        archive.writestr(entry, data, zipfile.ZIP_DEFLATED)


if __name__ == "__main__":
    package(Path(sys.argv[1]), *sys.argv[2:])
