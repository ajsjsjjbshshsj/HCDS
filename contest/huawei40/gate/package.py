"""Build the contest upload from the standalone implementation."""
from pathlib import Path
import argparse
import hashlib
import zipfile


def package(directory, keep_p5=False):
    directory.mkdir(parents=True, exist_ok=True)
    code = Path(__file__).with_name("Solution.cpp").read_bytes().replace(b"\r\n", b"\n")
    output = directory / "huawei40-duo-gate.zip"
    if keep_p5:
        flag = b"#define GATE_FIVE 1\n"
        assert code.count(flag) == 1
        code = code.replace(flag, b"#define GATE_FIVE 2\n")
        output = directory / "huawei40-duo-gate5.zip"
    info = zipfile.ZipInfo("Solution.cpp", (2026, 12, 27, 0, 0, 0))
    info.create_system = 3
    info.external_attr = 0o100644 << 16
    with zipfile.ZipFile(output, "w") as z:
        z.writestr(info, code, zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(output) as z:
        assert z.namelist() == ["Solution.cpp"] and z.read("Solution.cpp") == code
    print(output, "Solution.cpp SHA-256", hashlib.sha256(code).hexdigest())


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("directory", type=Path)
    cli.add_argument("--keep-p5", action="store_true", help="keep FGD P5 and use adaptive P4")
    args = cli.parse_args()
    package(args.directory, args.keep_p5)
