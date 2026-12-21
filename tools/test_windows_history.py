"""Exercise the counter probe with simulated saves, without running a Windows binary."""
from datetime import date, timedelta
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET


class HistoryProbe(unittest.TestCase):
    def measure(self, prior, values, corrupt=False):
        probe = runpy.run_path("tools/windows-history-probe.py")
        initial = (date.today() - timedelta(days=prior)).isoformat()

        def save(args, check):
            source = Path(args[1]) / probe["name"] / probe["index"]
            dest = Path(args[2]) / probe["name"] / probe["index"]
            dest.parent.mkdir(parents=True)
            tree = ET.parse(source)
            edited = tree.find(".//Item[@type='Draft']//Item[@type='Text']")
            for key, delta in (("words", 2), ("chars", 11)):
                edited.set(key, str(int(edited.attrib[key]) + delta))
            row, = tree.findall(".//Day")
            if prior:
                if corrupt:
                    row.set("draft", "0")
                row = ET.SubElement(tree.getroot(), "Day", date=probe["today"])
            row.attrib.update(dict(zip(probe["keys"], map(str, values))))
            tree.write(dest, encoding="utf-8")

        with tempfile.TemporaryDirectory() as tmp, patch("subprocess.run", side_effect=save):
            return probe["probe"](Path(tmp), initial)

    def test_preserve_and_add(self):
        self.assertTrue(self.measure(0, (9, 6, 51, 39)))
        self.assertTrue(self.measure(1, (2, 0, 11, 0)))

    def test_partial_or_double_count(self):
        self.assertFalse(self.measure(0, (8, 6, 51, 39)))
        self.assertFalse(self.measure(1, (2, 0, 22, 0)))

    def test_reset_and_stale(self):
        for prior in (0, 1):
            self.assertFalse(self.measure(prior, (0, 0, 0, 0)))
        self.assertFalse(self.measure(0, (7, 6, 40, 39)))
        self.assertFalse(self.measure(0, (9, 0, 51, 0)))
        self.assertFalse(self.measure(1, (2, 0, 11, 0), corrupt=True))
