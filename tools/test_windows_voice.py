import runpy
import unittest

audit = runpy.run_path("tools/windows-voice-audit.py")


class Voices(unittest.TestCase):
    def test_partitions(self):
        groups = [audit["expected"](None, None)]
        for model in ("qwen3-tts-1.7b-q8", "qwen3-tts-0.6b-q8"):
            for gender in ("male", "female"):
                groups.append(audit["expected"](gender, model))
        self.assertEqual(list(map(len, groups)), [48, 21, 21, 21, 21])
        self.assertEqual(len(set.union(*groups)), 132)

    def test_coverage(self):
        expected = {"pocket-en female1"}
        rows = [f"PASS  {kind}: pocket-en female1: sound" for kind in (221, 275)]
        self.assertTrue(audit["verify"](rows, expected))
        for bad in (rows[:1], rows + rows, rows + ["PASS  275: other: sound"]):
            self.assertFalse(audit["verify"](bad, expected))
