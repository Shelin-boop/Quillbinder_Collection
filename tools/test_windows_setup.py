import hashlib
import json
from pathlib import Path
import runpy
import tempfile
import unittest
import zipfile

audit = runpy.run_path("tools/windows-full-setup.py")


class FullSetup(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        for name in ("quillbinder.exe", "qbwan.dll"):
            (self.folder / name).write_bytes(b"synthetic")
        builtin = self.folder / "builtin-addons"
        builtin.mkdir()
        (self.folder / "full-addons").mkdir()
        for name in Path("packaging/builtin-addons.txt").read_text().splitlines():
            if name and not name.startswith("#") and name != "wan-sync":
                (builtin / (name + ".qbpkg")).write_bytes(b"fixture")
        self.package(builtin / "tool-story-arc.qbpkg", "tool-story-arc", ["plugins/qb-story-arc.dll"])
        for name, files in audit["EXTRAS"].items():
            self.package(self.path(name), name, files)

    def path(self, name):
        return self.folder / "full-addons" / (name + "-windows.qbpkg")

    def package(self, path, name, files, data=b"x", platform="windows-x64"):
        entries = [{"path": f, "size": 1, "sha256": hashlib.sha256(b"x").hexdigest()} for f in files]
        with zipfile.ZipFile(path, "w") as archive:
            archive.writestr("manifest.json", json.dumps({
                "kind": "addon", "id": name, "platform": platform, "files": entries}))
            for f in files:
                archive.writestr("payload/" + f, data)

    def test_complete(self):
        audit["verify"](self.folder)

    def test_missing_engine(self):
        self.path("ai-engine").unlink()
        with self.assertRaises(FileNotFoundError):
            audit["verify"](self.folder)

    def test_wrong_platform(self):
        self.package(self.path("ai-engine"), "ai-engine", ["engine/lib/qbai.dll"], platform="linux")
        with self.assertRaisesRegex(ValueError, "platform"):
            audit["verify"](self.folder)

    def test_corrupt_content(self):
        self.package(self.path("ai-engine"), "ai-engine", ["engine/lib/qbai.dll"], data=b"y")
        with self.assertRaisesRegex(ValueError, "digest"):
            audit["verify"](self.folder)

    def test_missing_fallback(self):
        self.package(self.path("voice-engine"), "voice-engine", ["engine/lib/qbvoice-avx2.dll"])
        with self.assertRaisesRegex(ValueError, "native files"):
            audit["verify"](self.folder)
