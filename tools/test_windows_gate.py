"""The gate of the test runs: tests/release_gate_tests.py with the other static checks (windows-readiness.yml)."""
from pathlib import Path
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Gate(unittest.TestCase):
    def test_gate(self):
        run = subprocess.run([sys.executable, "-I", "tests/release_gate_tests.py"], cwd=ROOT, capture_output=True, text=True)
        failed = "\n".join(line for line in run.stdout.splitlines() if not line.startswith(("PASS", "==")))
        self.assertEqual(run.returncode, 0, failed + run.stderr)
        self.assertIn("\n0 failure(s)", run.stdout)


if __name__ == "__main__":
    unittest.main()
