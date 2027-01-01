"""Offline Windows feed checks with synthetic files and no signing."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


def windows_setting(name):
    cmake = (Path(__file__).resolve().parents[1] / "CMakeLists.txt").read_text(encoding="utf-8")
    value, = re.findall(rf'^set\({name} "([^"]*)"\)$', cmake, re.MULTILINE)
    return value


VERSION = windows_setting("APP_VERSION_WINDOWS")
LABEL = windows_setting("APP_VERSION_LABEL_WINDOWS")
INSTALLER = f"Quillbinder-{VERSION}-Windows.exe"
# what the update file calls it: the programs up to 0.115 take no other name (tools/file_names.py)
NAMED = f"Quillbinder-{VERSION}-full-windows-x64-setup.exe"


class WindowsFeed(unittest.TestCase):
    def test_full_installer_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            name = INSTALLER
            dist = root / "dist"
            dist.mkdir()
            (dist / name).write_bytes(b"synthetic full setup")
            output = root / "feed.json"
            subprocess.run([sys.executable, str(Path(__file__).with_name("update-feed.py")),
                            "--windows-full-only", "--dist", str(dist), "--out", str(output), "--tag", "test",
                            "--repo", "test/fixture", "--system", "windows-x64"],
                           check=True, stdout=subprocess.PIPE)
            program = json.loads(output.read_text(encoding="utf-8"))["systems"]["windows-x64"]["program"]
            self.assertEqual(program["runtime"], "win64-qt6.12-msvc-r2")
            self.assertNotIn("setup", program)
            self.assertNotIn("update", program)
            self.assertEqual(program["setupFull"]["name"], NAMED)
            self.assertTrue(program["setupFull"]["url"].endswith("/" + name))
            self.assertEqual(program["setupFull"]["sha256"], hashlib.sha256(b"synthetic full setup").hexdigest())
            # (2027-01-01) the program shows these lines as they are: no placeholder of the guides in them
            self.assertTrue(program["whatsNew"])
            self.assertNotIn("{{", "".join(program["whatsNew"]))

    def test_news_are_whole_sentences(self):
        # Windows 0.113.0: the check for updates shows the first bold beginnings of the version's points in docs/CHANGES.md, and nothing
        # around them ("The token.", "While the locks are closed,." in 0.112.0)
        text = (Path(__file__).resolve().parents[1] / "docs/CHANGES.md").read_text(encoding="utf-8")
        section = re.search(rf"^## Windows {re.escape(VERSION)}\b.*?$(.*?)(?=^## |\Z)", text, re.M | re.S)
        self.assertTrue(section, "docs/CHANGES.md has no entry of this version")
        starts = re.findall(r"^- \*\*(.+?)\*\*", section[1], re.M)
        self.assertTrue(starts)
        for start in starts:
            with self.subTest(start=start):
                self.assertGreaterEqual(len(start.split()), 4)
                self.assertRegex(start, r"[^.][.!?]$")

    def test_reject_incomplete_or_ambiguous_distribution(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            output = root / "feed.json"
            command = [sys.executable, str(Path(__file__).with_name("update-feed.py")),
                       "--windows-full-only", "--dist", str(dist), "--out", str(output),
                       "--tag", "test", "--repo", "test/fixture", "--system", "windows-x64"]

            def refused(*args):
                result = subprocess.run(command + list(args), capture_output=True)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertFalse(output.exists())

            refused()
            setup = dist / INSTALLER
            setup.touch()
            refused()
            setup.write_bytes(b"test")
            refused("--runtime", "wrong")
            refused("--out", str(dist / "feed.json"))
            refused("--previous", str(root / "absent.json"))
            invalid = root / "previous.json"
            invalid.write_text('{"format": 99}', encoding="utf-8")
            refused("--previous", str(invalid))
            (dist / "older.qbpkg").write_bytes(b"test")
            refused()
            setup.rename(dist / "wrong-setup.exe")
            (dist / "older.qbpkg").unlink()
            refused()

    def test_revocation_survives_windows_refresh(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            installer = dist / INSTALLER
            installer.write_bytes(b"fixture")
            previous = root / "previous.json"
            other = {"addons": [{"id": "test", "version": "1"}]}
            key = "1234567890abcdef"
            previous.write_text(json.dumps({"format": 1, "systems": {"other": other},
                                            "revoked": [key, "invalid", key]}), encoding="utf-8")
            for n in range(2):
                prior_bytes = previous.read_bytes()
                out = root / f"result-{n}.json"
                subprocess.run([sys.executable, str(Path(__file__).with_name("update-feed.py")),
                                "--dist", str(dist), "--out", str(out), "--previous", str(previous),
                                "--tag", "test", "--repo", "test/fixture", "--system", "windows-x64"],
                               check=True, stdout=subprocess.PIPE)
                feed = json.loads(out.read_text(encoding="utf-8"))
                self.assertIn(key, feed["revoked"])
                self.assertEqual(feed["revoked"].count(key), 1)
                self.assertNotIn("invalid", feed["revoked"])
                self.assertEqual(previous.read_bytes(), prior_bytes)
                self.assertEqual(set(feed["systems"]), {"windows-x64", "other"})
                self.assertEqual(feed["systems"]["other"], other)
                program = feed["systems"]["windows-x64"]["program"]
                self.assertEqual((program["version"], program["label"]), (VERSION, LABEL))
                self.assertEqual(program["setupFull"]["name"], NAMED)
                self.assertNotIn("setup", program)
                self.assertNotIn("update", program)
                previous = out


if __name__ == "__main__":
    unittest.main()
