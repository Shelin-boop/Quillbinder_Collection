"""The release gate's reading of the Windows system test (tools/windows-system-verdict.py), with synthetic accounting."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).with_name("windows-system-verdict.py")
verdict = runpy.run_path(str(TOOL))["verdict"]


def campaign(cases, shards=12, selection="selection missing [] duplicates [] unknown 0",
             results="results missing [] duplicates [] unknown 0"):
    lines = ["SHARD %d 26 26 exact" % i for i in range(shards)]
    lines += ["CASE %d %s %s" % (i % 12, cid, issues) for i, (cid, issues) in enumerate(cases)]
    lines += [selection, results, "U-06 cross-shard messages 40 technical language review []"]
    return "\n".join(lines) + "\n"


CLEAN = [("C-13", "clean"), ("S-Z02", "clean"), ("U-07", "clean")]
EXTERNAL = [("S-F11", "failed-1,case-skip@2"), ("S-F12", "failed-1,case-skip@2"), ("S-F13", "failed-1,case-skip@2"),
            ("S-F14", "failed-1,case-skip@2"), ("S-F15", "failed-1,case-skip@2")]


class SystemVerdict(unittest.TestCase):
    def test_clean_run_passes(self):
        passed, lines = verdict(campaign(CLEAN))
        self.assertTrue(passed, lines)

    def test_external_skips_pass_and_are_named(self):
        passed, lines = verdict(campaign(CLEAN + EXTERNAL))
        self.assertTrue(passed, lines)
        self.assertIn("skipped S-F13 (takeover and reunion on two computers (on one runner in the development build))", lines)
        self.assertEqual(lines[0], "cases: 8, clean: 3, skipped outside the runner's reach: 5")

    def test_failure_of_an_external_case_fails(self):
        for issues in ("failed-2,case-skip@2,case-fail@9", "failed-1,case-fail@4", "case-timeout,failed-1",
                       "failed-1,case-skip@2,verify-no-clean-summary", "failed-1,case-skip@2,missing-facts"):
            with self.subTest(issues=issues):
                passed, lines = verdict(campaign(CLEAN + [("S-F13", issues)]))
                self.assertFalse(passed)
                self.assertIn("problem: S-F13: " + issues, lines)

    def test_skip_of_another_case_fails(self):
        passed, lines = verdict(campaign(CLEAN + [("S-A08", "failed-1,case-skip@2")]))
        self.assertFalse(passed)
        passed, _ = verdict(campaign(CLEAN + [("U-07", "failed-1,case-fail@12")]))
        self.assertFalse(passed)

    def test_incomplete_campaign_fails(self):
        self.assertFalse(verdict(campaign(CLEAN, shards=11))[0])
        self.assertFalse(verdict(campaign(CLEAN).replace("SHARD 3 26 26 exact", "SHARD 3 26 25 mismatch"))[0])
        self.assertFalse(verdict(campaign(CLEAN, selection="selection missing ['U-07'] duplicates [] unknown 0"))[0])
        self.assertFalse(verdict(campaign(CLEAN, results="results missing [] duplicates ['C-13'] unknown 0"))[0])
        self.assertFalse(verdict(campaign([]))[0])
        self.assertFalse(verdict("")[0])

    def test_command_line(self):
        with tempfile.TemporaryDirectory() as tmp:
            good, bad = Path(tmp, "good.txt"), Path(tmp, "bad.txt")
            good.write_text(campaign(CLEAN + EXTERNAL), encoding="utf-8")
            bad.write_text(campaign(CLEAN + [("U-07", "failed-1,case-fail@3")]), encoding="utf-8")
            run = lambda p: subprocess.run([sys.executable, "-I", str(TOOL), str(p)], capture_output=True, text=True)
            ok, no = run(good), run(bad)
            self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
            self.assertIn("verdict: passed", ok.stdout)
            self.assertEqual(no.returncode, 1)
            self.assertIn("verdict: not passed", no.stdout)


if __name__ == "__main__":
    unittest.main()
