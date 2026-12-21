"""Portable controls for the Windows regression archive, using synthetic logs."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZipFile


class RegressionEvidence(unittest.TestCase):
    def audit(self, lines, suite="v0990k", extra=0, summary="0 failure(s)"):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            count = sum(line.startswith("PASS") for line in lines)
            (root / "tests-run.log").write_text(f"{suite} rc=0 pass={count + extra} fail=0 time=1s 0 failure(s)\n")
            with ZipFile(root / "test-output.zip", "w") as archive:
                archive.writestr(suite + ".txt", "\r\n".join([*lines, summary, ""]))
            result = subprocess.run([sys.executable, "-I", "tools/windows-regression-audit.py", folder, suite],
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

    def test_recount_ordinary_suite(self):
        lines = ["PASS  example", "SKIP  private fixture path"]
        code, report = self.audit(lines, "v0940b")
        self.assertEqual(code, 0, report)
        self.assertIn("ARCHIVED_PASS 1 SKIP_MARKERS 1", report)
        for changes in ({"extra": 1}, {"summary": ""}, {"summary": "10 failure(s)"}):
            code, report = self.audit(lines, "v0940b", **changes)
            self.assertNotEqual(code, 0)
            self.assertNotIn("private fixture path", report)

    def test_drag_diagnostics_only_emit_fixed_fields(self):
        lines = ["PASS dragging with the mouse from the binder to the header bar loads the document",
                 "Drag preconditions: active/source/target/scale true false true true",
                 "Drag preconditions: active/source/target/scale true true true true private fixture path",
                 "Drag native input failed"]
        code, report = self.audit(lines, "m6")
        self.assertEqual(code, 0, report)
        self.assertIn("DRAG m6 active/source/target/scale true false true true", report)
        self.assertIn("DRAG m6 native input failed", report)
        self.assertNotIn("private fixture path", report)
