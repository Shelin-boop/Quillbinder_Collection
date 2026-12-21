"""Emit only checksums and numeric metadata for the synthetic exchange fixture."""
from hashlib import sha256
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET


def fingerprint(root):
    folder = root / "Harbor Test.quillbinder"
    index = folder / "Harbor Test.qbx"
    files = [index, *sorted(folder.glob("content/*/text.md"))]
    data = ET.parse(index)
    if len(files) != 4 or data.getroot().get("title") != "Harbor Test":
        raise ValueError("Unexpected exchange project")
    for number, path in enumerate(files):
        print("EXCHANGE", root.name, number, sha256(path.read_bytes()).hexdigest())
    for element in data.iter():
        if element.tag not in ("Item", "Day", "Targets"):
            continue
        for key in ("modified", "chars", "words", "date", "draft", "draftChars",
                    "other", "otherChars", "sessionStart"):
            value = element.get(key, "")
            if re.fullmatch(r"[0-9T:.+-]{1,30}", value):
                print("METRIC", root.name, element.tag, key, value)


if __name__ == "__main__":
    fingerprint(Path(sys.argv[1]))
