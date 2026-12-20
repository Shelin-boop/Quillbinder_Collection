"""Measure the first edit of a complete synthetic project without local UI state."""
from datetime import date, timedelta
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

name = "Harbor Test.quillbinder"
index = "Harbor Test.qbx"
today = date.today().isoformat()
keys = ("draft", "other", "draftChars", "otherChars")


def counts(path, day):
    row, = ET.parse(path).findall(f".//Day[@date='{day}']")
    return tuple(int(row.attrib[k]) for k in keys)


def probe(root, original_day):
    folder = root / name
    shutil.copytree(Path("tests/interop") / name, folder)
    if sum(p.is_file() for p in folder.rglob("*")) != 4:
        raise ValueError("Unexpected fixture contents")
    src = folder / index
    old = b'<Day date="2026-12-19"'
    data = src.read_bytes()
    if data.count(old) != 1:
        raise ValueError("Unexpected history fixture")
    src.write_bytes(data.replace(old, f'<Day date="{original_day}"'.encode()))
    before = counts(src, original_day)
    if before != (7, 6, 40, 39):
        raise ValueError("Unexpected initial counts")
    subprocess.run(["build/qb_roundtrip.exe", str(root), str(root / "edited"), "outbound"], check=True)
    if today != date.today().isoformat():
        raise RuntimeError("Probe crossed midnight")
    saved = root / "edited" / name / index
    after = counts(saved, today)
    same_day = original_day == today
    print("Same day" if same_day else "Next day", "prior counts", before, "today after edit", after, flush=True)
    if not same_day and counts(saved, original_day) != before:
        print("Previous day changed", flush=True)
        return False
    baseline = before if same_day else (0, 0, 0, 0)
    return after[0] > baseline[0] and after[2] > baseline[2] and after[1::2] == baseline[1::2]


if __name__ == "__main__":
    results = []
    for initial in (today, (date.fromisoformat(today) - timedelta(days=1)).isoformat()):
        with tempfile.TemporaryDirectory() as tmp:
            results.append(probe(Path(tmp), initial))
    if not all(results):
        raise SystemExit("Daily counts did not preserve prior writing and include the first edit")
