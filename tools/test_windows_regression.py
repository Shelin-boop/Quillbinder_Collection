"""Portable controls for the Windows regression archive, using synthetic logs."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile


class RegressionEvidence(unittest.TestCase):
    def audit(self, lines):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            count = sum(line.startswith("PASS") for line in lines)
            (root / "tests-run.log").write_text(f"v0990k rc=0 pass={count} fail=0 time=1s 0 failure(s)\n")
            with ZipFile(root / "test-output.zip", "w") as archive:
                archive.writestr("v0990k.txt", "\r\n".join([*lines, "0 failure(s)", ""]))
            result = subprocess.run([sys.executable, "-I", "tools/windows-regression-audit.py", folder, "v0990k"],
                                    capture_output=True, text=True)
            return result.returncode, result.stdout + result.stderr

    def test_key_imports(self):
        positive = "PASS  Import a Key File: a v4 Curve25519 key made by gpg is taken as my key"
        negative = "PASS  Import a Key File: an RSA key is refused with a sentence"
        code, report = self.audit([positive, negative])
        self.assertEqual(code, 0, report)
        for lines in ([negative], [positive], [positive, negative, positive],
                      [positive, negative, "  SKIPPED  private fixture path"]):
            with self.subTest(lines=lines):
                code, report = self.audit(lines)
                self.assertNotEqual(code, 0)
                self.assertIn("Unclean regression suites: v0990k", report)
                self.assertNotIn("private fixture path", report)
