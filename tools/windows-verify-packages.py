"""Compare the unsigned Windows stage with its signed copy before assembly."""
import base64
import io
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def compare(before, after):
    with zipfile.ZipFile(before) as src, zipfile.ZipFile(after) as dst:
        for archive in (src, dst):
            if len(set(archive.namelist())) != len(archive.namelist()):
                raise ValueError("Duplicate package member")
        names = set(src.namelist())
        if "manifest.json" not in names or set(dst.namelist()) != names | {"manifest.sig"}:
            raise ValueError("Unexpected signed package inventory")
        for name in names - {"manifest.sig"}:
            if name.startswith("packages/") and name.endswith(".qbpkg"):
                compare(io.BytesIO(src.read(name)), io.BytesIO(dst.read(name)))
            else:
                with src.open(name) as a, dst.open(name) as b:
                    while True:
                        chunk = a.read(1024 * 1024)
                        if chunk != b.read(1024 * 1024):
                            raise ValueError("Package contents changed during signing")
                        if not chunk:
                            break


def inventory(folder):
    files = {p.name: p for p in folder.glob("*.qbpkg")}
    if not files or any(p.is_symlink() or not p.is_file() for p in files.values()):
        raise ValueError("Expected regular package files")
    return files


def verify(stage, signed):
    originals, copies = inventory(stage), inventory(signed)
    if originals.keys() != copies.keys():
        raise ValueError("Signed package names differ from build")
    for name, source in originals.items():
        compare(source, copies[name])

    # Reuse the package verifier with the trust anchor compiled into Quillbinder.
    source = (ROOT / "src/core/Signing.cpp").read_text(encoding="utf-8")
    key, = re.findall(r'constexpr char kReleaseKey\[\] = "([0-9a-f]{64})";', source)
    der = bytes.fromhex("302a300506032b6570032100" + key)
    with tempfile.TemporaryDirectory() as tmp:
        pem = Path(tmp) / "release.pub"
        pem.write_bytes(b"-----BEGIN PUBLIC KEY-----\n" + base64.b64encode(der)
                        + b"\n-----END PUBLIC KEY-----\n")
        subprocess.run([sys.executable, "-I", str(ROOT / "tools/make-package.py"),
                        "verify", "--release-key", str(pem), *map(str, copies.values())],
                       check=True, stdout=subprocess.DEVNULL)
    print(f"Verified {len(copies)} Windows packages including nested contents")


if __name__ == "__main__":
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
