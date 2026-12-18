"""Offline Windows feed checks with synthetic files and no signing."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class WindowsFeed(unittest.TestCase):
    def test_revocation_survives_windows_refresh(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            (dist / "Quillbinder-0.109.0-setup.exe").write_bytes(b"fixture")
            previous = root / "previous.json"
            other = {"addons": [{"id": "test", "version": "1"}]}
            key = "1234567890abcdef"
            previous.write_text(json.dumps({"format": 1, "systems": {"other": other},
                                            "revoked": [key, "invalid", key]}), encoding="utf-8")
            for n in range(2):
                out = root / f"result-{n}.json"
                subprocess.run([sys.executable, str(Path(__file__).with_name("update-feed.py")),
                                "--dist", str(dist), "--out", str(out), "--previous", str(previous),
                                "--tag", "test", "--repo", "test/fixture", "--system", "windows-x64"],
                               check=True, stdout=subprocess.PIPE)
                feed = json.loads(out.read_text(encoding="utf-8"))
                self.assertIn(key, feed["revoked"])
                self.assertEqual(feed["revoked"].count(key), 1)
                self.assertNotIn("invalid", feed["revoked"])
                self.assertEqual(feed["systems"]["other"], other)
                program = feed["systems"]["windows-x64"]["program"]
                self.assertEqual((program["version"], program["label"]), ("0.109.0", "rc10"))
                self.assertIn("setup", program)
                previous = out


if __name__ == "__main__":
    unittest.main()
