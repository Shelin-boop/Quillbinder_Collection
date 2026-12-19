import runpy
import unittest

verify = runpy.run_path("tools/windows-models.py")["verify"]


class CatalogTests(unittest.TestCase):
    def setUp(self):
        self.part = {"size": 1, "asset": "one", "sha256": "a" * 64}
        self.file = {"size": 2, "sha256": "b" * 64,
                     "parts": [self.part, dict(self.part, asset="two")]}
        self.catalog = {"release": "models-4", "models": [
            {"files": [self.file]}, {"release": "models-2", "files": [self.part]}]}
        pin = (1, "sha256:" + "a" * 64)
        self.releases = {"models-4": {"one": pin, "two": pin}, "models-2": {"one": pin}}

    def test_split_and_override(self):
        self.assertEqual(verify(self.catalog, self.releases), 3)

    def test_missing_part(self):
        del self.releases["models-4"]["two"]
        with self.assertRaises(ValueError):
            verify(self.catalog, self.releases)

    def test_wrong_digest(self):
        self.releases["models-2"]["one"] = (1, "sha256:" + "c" * 64)
        with self.assertRaises(ValueError):
            verify(self.catalog, self.releases)

    def test_truncated_split(self):
        self.file["size"] = 1
        with self.assertRaises(ValueError):
            verify(self.catalog, self.releases)

    def test_empty(self):
        with self.assertRaises(ValueError):
            verify({"models": []}, {})
