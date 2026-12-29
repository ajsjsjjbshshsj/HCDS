"""Build the contest upload from the standalone implementation."""
from pathlib import Path
import hashlib
import sys
import zipfile


def package(directory):
    directory.mkdir(parents=True, exist_ok=True)
    code = Path(__file__).with_name("Solution.cpp").read_bytes().replace(b"\r\n", b"\n")
    output = directory / "huawei40-duo-plus.zip"
    info = zipfile.ZipInfo("Solution.cpp", (2026, 12, 28, 0, 0, 0))
    info.create_system = 3
    info.external_attr = 0o100644 << 16
    with zipfile.ZipFile(output, "w") as z:
        z.writestr(info, code, zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(output) as z:
        assert z.namelist() == ["Solution.cpp"] and z.read("Solution.cpp") == code
    print(output, "Solution.cpp SHA-256", hashlib.sha256(code).hexdigest())


if __name__ == "__main__":
    package(Path(sys.argv[1]))
