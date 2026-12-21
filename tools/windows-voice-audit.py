"""Require each real voice to pass both sound and loudness checks exactly once."""
from collections import Counter
import os
from pathlib import Path
import re
import sys


def expected(group, model):
    if not group:
        models = [f"pocket-{lang}" for lang in "en de fr es it pt nl".split()] + ["phonon-en"]
        return {f"{m} {gender}{n}" for m in models for gender in ("female", "male") for n in range(1, 4)}
    if group not in ("female", "male") or model not in ("qwen3-tts-1.7b-q8", "qwen3-tts-0.6b-q8"):
        raise ValueError("Invalid voice selection")
    return {f"{model} {lang} {group}{n}" for lang in "en de es fr pt it ru".split() for n in range(1, 4)}


def verify(lines, voices):
    seen = Counter()
    for line in lines:
        match = re.match(r"^PASS\s+(221|275): ([^:]+):", line)
        if match:
            seen[match.groups()] += 1
    return seen == Counter((kind, voice) for kind in ("221", "275") for voice in voices)


if __name__ == "__main__":
    voices = expected(os.getenv("QB_VOICE_GROUP"), os.getenv("QB_VOICE_MODEL"))
    if not verify(Path(sys.argv[1]).read_text(encoding="utf-8", errors="replace").splitlines(), voices):
        sys.exit("Incomplete, duplicate or unexpected voice results")
    print("Verified sound and loudness for", len(voices), "voices")
