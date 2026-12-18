"""Portable controls for the Windows evidence reader. Run from repository root."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import tempfile
import unittest

audit = runpy.run_path("tools/windows-system-audit.py")


class Accounting(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def clean(self, cid, folder):
        folder.mkdir(parents=True)
        (folder / "result.line").write_text(f"{cid} rc=0 verify=0 pass=1 fail=0 time=1s")
        (folder / "facts.json").write_text("{}")
        for stage, end in (("case", cid), ("verify", "verify")):
            (folder / (stage + ".log")).write_bytes(f"PASS  ok\r\n0 failure(s)\r\nEND {end}\r\n".encode())

    def test_all_shards(self):
        listing = "".join(f"{cid} {q} {f} - title\r\n" for cid, q, f in audit["cases"])
        for i, ids in enumerate(audit["parts"]):
            shard = self.root / f"windows-system-results-{i}"
            results = shard / "results"
            results.mkdir(parents=True)
            (results / "cases.txt").write_bytes(listing.encode())
            selected = results / "selected.txt"
            selected.write_bytes(("\r\n".join(ids) + "\r\n").encode())
            for cid in ids:
                self.clean(cid, shard / "system-results" / cid)
        with redirect_stdout(StringIO()):
            self.assertEqual(audit["audit"](self.root), 0)
            selected.write_text(ids[0] + "\n" + ids[0])
            self.assertEqual(audit["audit"](self.root), 1)

    def test_compound_failure(self):
        d = self.root / "C-01"
        self.clean("C-01", d)
        (d / "result.line").write_text("C-01 rc=124 verify=9 pass=1 fail=0 time=5s")
        (d / "case.log").write_text("      SKIP  absent\nUNANSWERED  modal")
        issues = audit["classify"](d, "C-01")
        for issue in ("case-timeout124", "verify-exit-9", "case-incomplete", "case-skip@1", "case-unanswered@2"):
            self.assertIn(issue, issues)

    def test_missing(self):
        self.assertIn("missing-result", audit["classify"](self.root, "C-01"))


if __name__ == "__main__":
    unittest.main()
