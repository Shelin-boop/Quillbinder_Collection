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


def draft_counts(path):
    draft, = ET.parse(path).findall(".//Item[@type='Draft']")
    items = list(draft.iter("Item"))
    return tuple(sum(int(item.attrib[k]) for item in items) for k in ("words", "chars"))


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
    # Require the exact persisted manuscript delta, including the first edit.
    words, chars = (end - start for start, end in zip(draft_counts(src), draft_counts(saved)))
    if words <= 0 or chars <= 0:
        raise ValueError("Saved draft counts did not increase after appending text")
    expected = (baseline[0] + words, baseline[1], baseline[2] + chars, baseline[3])
    print("Expected daily counts", expected, flush=True)
    return after == expected


if __name__ == "__main__":
    results = []
    for initial in (today, (date.fromisoformat(today) - timedelta(days=1)).isoformat()):
        with tempfile.TemporaryDirectory() as tmp:
            results.append(probe(Path(tmp), initial))
    if not all(results):
        raise SystemExit("Daily counts did not preserve prior writing and include the first edit")
