"""Audit the unpacked full Windows installer, including every required native engine."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile

EXTRAS = {
    "ai-engine": {"engine/lib/qbai.dll"},
    "handwriting-engine": {"engine/lib/onnxruntime.dll"},
    "voice-engine": {"engine/lib/qbvoice.dll", "engine/lib/qbvoice-avx2.dll"},
    "media-extra-formats": {"media-extra/qtplugins/multimedia/ffmpegmediaplugin.dll"},
    "transcription-model": {"plugins/qb-transcription-model.dll"},
}


def check_package(path, expected, required):
    with zipfile.ZipFile(path) as archive:
        manifest = json.loads(archive.read("manifest.json"))
        if (manifest.get("kind"), manifest.get("id"), manifest.get("platform")) != (
                "addon", expected, "windows-x64"):
            raise ValueError(f"{expected}: wrong package or platform")
        entries = {item["path"]: item for item in manifest["files"]}
        if len(entries) != len(manifest["files"]) or not required <= entries.keys():
            raise ValueError(f"{expected}: missing native files or duplicate manifest entries")
        contents = [n[8:] for n in archive.namelist() if n.startswith("payload/") and not n.endswith("/")]
        if len(contents) != len(entries) or set(contents) != entries.keys():
            raise ValueError(f"{expected}: unexpected or missing payload")
        for name, item in entries.items():
            entry = archive.getinfo("payload/" + name)
            if entry.file_size != item["size"] or (name in required and not entry.file_size):
                raise ValueError(f"{expected}: wrong payload size")
            with archive.open(entry) as stream:
                digest = hashlib.file_digest(stream, "sha256").hexdigest()
            if digest != item["sha256"]:
                raise ValueError(f"{expected}: payload digest mismatch")


def verify(folder):
    for name in ("quillbinder.exe", "qbwan.dll"):
        if not (folder / name).is_file() or not (folder / name).stat().st_size:
            raise ValueError(f"Missing {name}")
    builtin = folder / "builtin-addons"
    inventory = Path(__file__).resolve().parents[1] / "packaging/builtin-addons.txt"
    for line in inventory.read_text(encoding="utf-8").splitlines():
        name = line.strip()
        if name and not name.startswith("#") and name != "wan-sync":
            if not (builtin / (name + ".qbpkg")).is_file():
                raise ValueError(f"Missing built-in {name}")
    check_package(builtin / "tool-story-arc.qbpkg", "tool-story-arc", {"plugins/qb-story-arc.dll"})
    for name, required in EXTRAS.items():
        check_package(folder / "full-addons" / (name + "-windows.qbpkg"), name, required)


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
    print("Full setup contains required program parts, Story Arc, media and all three engines")
