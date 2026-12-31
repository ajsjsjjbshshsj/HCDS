"""Expose two opt-in C++ strategies in a private build without editing the frozen tree."""
from pathlib import Path
import sys


def replace(s, old, new):
    if s.count(old) != 1:
        raise ValueError(f"expected one frozen dispatch site for {old!r}")
    return s.replace(old, new)


def generate(out):
    cpp = Path(__file__).resolve().parents[2] / "cpp"
    header = (cpp / "include/hcds/sp_tca_heft_scheduler.h").read_text(encoding="utf-8")
    impl = (cpp / "src/sp_tca_heft_scheduler.cpp").read_text(encoding="utf-8")
    # These two variants take the existing direct-tight path. Leave all gate logic intact.
    header = replace(header, "Single, Multi, Pressure,", "Compact, Select, Single, Multi, Pressure,")
    impl = '#include "compact_scan.h"\n#include "select_gate.h"\n' + impl
    impl = replace(impl, "case PruningLevel::Fast:", """case PruningLevel::Compact:
    case PruningLevel::Select:
    case PruningLevel::Fast:""")
    impl = replace(impl, "const auto hit = scan_windows(jobs, links[id], *scan_, stats);",
                   """const auto hit = level_ == PruningLevel::Compact || level_ == PruningLevel::Select
            ? compact_scan(jobs, links[id], stats)
            : scan_windows(jobs, links[id], *scan_, stats);""")
    # Decide before packing. Clearing touched buckets must remain unconditional:
    # a disabled position may sit between two enabled positions on different links.
    impl = replace(impl, "std::optional<double> tight;", """if (level_ == PruningLevel::Select)
                    row.on2 = select_scan(pos.inputs.size(), u, pos.lower, pos.duration);
                std::optional<double> tight;""")
    impl = replace(impl, "if (scan_) {\n                    auto& jobs",
                   """if (scan_ && (level_ != PruningLevel::Select || row.on2)) {
                    auto& jobs""")
    impl = replace(impl, "if (!scan_ || row.action", """if (!scan_ || (level_ == PruningLevel::Select && !row.on2)
                    || row.action""")
    (out / "hcds").mkdir(parents=True, exist_ok=True)
    for name, text in (("hcds/sp_tca_heft_scheduler.h", header), ("sp_tca_heft_scheduler.cpp", impl)):
        path = out / name
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
