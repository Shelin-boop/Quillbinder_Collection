import contextlib
import hashlib
import io
from pathlib import Path
import runpy
import tempfile
import unittest
import zipfile


audit = runpy.run_path("tools/windows-candidate-evidence.py")["audit"]


class Evidence(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        var = runpy.run_path("tools/update-feed.py")["cmake_var"]
        # (Windows 0.109.2) the development build names its setup without the label (packaging/windows/win-setup.sh); the
        # evidence tool gives it the release name, with the label, for its preview of the update file
        self.setup = self.root / f"Quillbinder-{var('APP_VERSION_WINDOWS')}-full-windows-x64-setup.exe"
        self.setup.write_bytes(b"fixture")
        digest = hashlib.sha256(b"fixture").hexdigest()
        (self.root / "full-setup.sha256").write_text(f"{digest}  {self.setup.name}\n")
        checks = ("full-built full-same-as-source full-payload full-starts full-reinstall full-digest "
                  "update-run update-waits-for-the-program no-admin-rights keeps-data "
                  "refuses-folder-without-rights nothing-outside").split()
        (self.root / "setup-run.log").write_text(
            "".join(f"check setup-{key}: ok\n" for key in checks) + "checks: 12 ok, 0 failed\n")
        summary = ["commit: " + "a" * 40]
        with zipfile.ZipFile(self.root / "test-output.zip", "w") as archive:
            for name in "v0109a v0108b v0106b fixes m8 storyarc v0100c v0990n v0950f v0920".split():
                summary.append(f"{name} rc=0 pass=1 fail=0 time=1s")
                archive.writestr(name + ".txt", b"PASS synthetic\n")
        summary.append("result: partial ok (focused)")
        (self.root / "summary.txt").write_text("\n".join(summary))

    def test_match(self):
        with contextlib.redirect_stdout(io.StringIO()):
            audit(self.root, "a" * 40)

    def test_binary_mode(self):
        path = self.root / "full-setup.sha256"
        binary = path.read_text().replace("  ", " *")
        path.write_bytes(binary.replace("\n", "\r\n").encode())
        with contextlib.redirect_stdout(io.StringIO()):
            audit(self.root, "a" * 40)

    def test_invalid_records(self):
        path = self.root / "full-setup.sha256"
        line = path.read_text()
        for bad in (line + line, line.replace("  ", " ?"), line.replace("  ", " **"),
                    line.replace(self.setup.name, "another.exe")):
            path.write_text(bad)
            with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "Installer"):
                audit(self.root, "a" * 40)

    def test_wrong_commit(self):
        with self.assertRaisesRegex(ValueError, "revision"):
            audit(self.root, "b" * 40)

    def test_wrong_bytes(self):
        self.setup.write_bytes(b"wrong")
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "Installer"):
            audit(self.root, "a" * 40)

    def test_legacy_zip_check_cannot_prove_source_match(self):
        log = self.root / "setup-run.log"
        log.write_text(log.read_text().replace("full-same-as-source", "full-same-as-zip"))
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "full-same-as-source"):
            audit(self.root, "a" * 40)

    def test_missing_result(self):
        (self.root / "setup-run.log").write_text("checks: 12 ok, 0 failed\n")
        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, "full-built"):
            audit(self.root, "a" * 40)
