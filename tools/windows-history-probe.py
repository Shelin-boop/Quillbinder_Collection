"""Measure the first edit of a complete synthetic project without local UI state."""
from datetime import date
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

name = "Harbor Test.quillbinder"
index = "Harbor Test.qbx"
today = date.today().isoformat()
keys = ("draft", "other", "draftChars", "otherChars")


def counts(path):
    row, = ET.parse(path).findall(f".//Day[@date='{today}']")
    return tuple(int(row.attrib[k]) for k in keys)


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    folder = root / name
    shutil.copytree(Path("tests/interop") / name, folder)
    if sum(p.is_file() for p in folder.rglob("*")) != 4:
        raise ValueError("Unexpected fixture contents")
    src = folder / index
    old = b'<Day date="2026-12-19"'
    data = src.read_bytes()
    if data.count(old) != 1:
        raise ValueError("Unexpected history fixture")
    src.write_bytes(data.replace(old, f'<Day date="{today}"'.encode()))
    before = counts(src)
    if before != (7, 6, 40, 39):
        raise ValueError("Unexpected initial counts")
    subprocess.run(["build/qb_roundtrip.exe", str(root), str(root / "edited"), "outbound"], check=True)
    if today != date.today().isoformat():
        raise RuntimeError("Probe crossed midnight")
    after = counts(root / "edited" / name / index)
    print("Synthetic daily counts before", before, "after", after, flush=True)
    if after[0] <= before[0] or after[2] <= before[2] or after[1::2] != before[1::2]:
        raise SystemExit("Same-day counts did not preserve prior writing and include the new edit")
