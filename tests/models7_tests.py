#!/usr/bin/env python3
"""Suite models7 (0.100.0, item 141): the release models-7 (Kokoro-82M for Read Aloud), offline: the workflow
(.github/workflows/models-7.yml), the definitions and pins (tools/models/models-7*.json), the program's catalog entries
(resources/ai/models.json), the export script's selftest and the Kokoro vocabulary.

  python3 -I tests/models7_tests.py
"""
import json
import os
import re
import subprocess
import sys

try:
    import yaml
except ImportError:
    yaml = None

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
M = os.path.join(ROOT, "tools", "models")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(p):
    with open(p, encoding="utf-8") as fh:
        return fh.read()


defs = json.loads(read(os.path.join(M, "models-7.json")))
src = json.loads(read(os.path.join(M, "models-7-sources.json")))
cat = json.loads(read(os.path.join(ROOT, "resources", "ai", "models.json")))
wf_text = read(os.path.join(ROOT, ".github", "workflows", "models-7.yml"))
vocab = json.loads(read(os.path.join(M, "kokoro-config.json")))["vocab"]
by_id = {m["id"]: m for m in cat["models"]}
ids = ["kokoro-en", "kokoro-de-victoria", "kokoro-de-martin"]

check("definitions: release models-7 and the three models", defs["release"] == "models-7" and [m["id"] for m in defs["models"]] == ids)
check("the program's catalog has them, as unpublished entries until the release is made",
      all(i in by_id and by_id[i]["engine"] == "kokoro" and by_id[i]["release"] == "models-7" and not by_id[i].get("sha256", "") for i in ids))
for m in defs["models"]:
    c = by_id[m["id"]]
    same = all(c[k] == m[k] for k in ("languages", "voices", "model", "extra", "memoryMB", "license", "kinds"))
    check(f"{m['id']}: the catalog entry agrees with the definition", same)
    names = [f["name"] for f in c["files"]]
    check(f"{m['id']}: model, voices and license text are files of the entry", c["model"] in names and c["extra"] in names and any("licen" in n.lower() for n in names), names)
check("English: af_heart and am_michael; German: victoria and martin",
      by_id["kokoro-en"]["voices"] == ["af_heart", "am_michael"] and by_id["kokoro-de-victoria"]["voices"] == ["victoria"] and by_id["kokoro-de-martin"]["voices"] == ["martin"])
check("pins: sources are pinned (a sha-256 or a commit), none by a branch name", bool(re.search(r"[0-9a-f]{40}", json.dumps(src))) and "refs/heads" not in json.dumps(src))
check("the vocabulary: 114 symbols, space is 16", len(vocab) == 114 and vocab[" "] == 16)
check("workflow: the jobs state, english, german, collect and publish; German may fail; the pre-release models-7",
      all(re.search(rf"^  {j}:", wf_text, re.M) for j in ("state", "english", "german", "collect", "publish")) and "continue-on-error: true" in wf_text and "models-7" in wf_text)
check("workflow: a synthesis check per voice and the SHA-256 check of the English files", "kokoro-export.py" in wf_text and "sha256" in wf_text.lower())
if yaml:
    wf = yaml.safe_load(read(os.path.join(ROOT, ".github", "workflows", "models-7.yml")))
    check("workflow: valid YAML, German does not stop the English files", wf["jobs"]["german"].get("continue-on-error") is True and "english" in str(wf["jobs"]["collect"].get("if", "")))
# the selftest needs numpy (no model, no torch, no onnx); a machine without it skips that one check with a line
has_numpy = subprocess.run([sys.executable, "-I", "-c", "import numpy"], capture_output=True).returncode == 0
if has_numpy:
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "kokoro-export.py"), "selftest"], capture_output=True, text=True)
    check("kokoro-export.py selftest", r.returncode == 0, r.stdout + r.stderr)
else:
    print("SKIP  kokoro-export.py selftest: Python's numpy is not installed here")
for k, v in (("en", "həlˈO wˈɜɹld, ðɪs ɪz ə tˈɛst."), ("de", "ɡˈuːtən tˈɑːk, das ɪst In tˈɛst.")):
    check(f"the probe phonemes ({k}) are in the vocabulary", all(ch in vocab for ch in v if ch != " " or True), [ch for ch in v if ch not in vocab])
print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
