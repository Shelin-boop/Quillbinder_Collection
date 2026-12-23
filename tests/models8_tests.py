#!/usr/bin/env python3
"""Suite models8 (0.110.0): the release models-8, the project's own copy of the Translation Helper's model Hy-MT3 7B small, offline: the
workflow (.github/workflows/models-8.yml), the pins against the add-on's catalog, and tools/models/copy-model.py with a made-up file.

  python3 -I tests/models8_tests.py
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
M = os.path.join(ROOT, "tools", "models")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(*path):
    with open(os.path.join(*path), "rb") as fh:
        return fh.read()


def sha(data):
    return hashlib.sha256(data).hexdigest()


# ---- the pins and the add-on's catalog name the same file
sources = json.loads(read(M, "models-8-sources.json"))
model = sources["groups"]["hy-mt3-7b-small"]["files"][0]
license_pin = sources["groups"]["license"]["files"][0]
catalog = json.loads(read(ROOT, "addons", "translation-proofreading", "source", "resources", "catalog.json"))
entry = next(m for m in catalog["models"] if m["id"] == "hy-mt3-7b-small")
weights = next(f for f in entry["files"] if f["name"] == entry["weights"])
check("the pin of the model is the file the Translation Helper's catalog names (name, size, SHA-256, commit)",
      (model["path"], model["size"], model["sha256"]) == (weights["name"], weights["size"], weights["sha256"])
      and sources["groups"]["hy-mt3-7b-small"]["revision"] in entry["source"])
if entry["release"] == sources["release"]:   # the add-on downloads the project's copy
    parts = weights.get("parts", [])
    check("the catalog's parts: each below 2 GiB, together the whole file, no address of another page",
          len(parts) == 2 and all(p["size"] < 2 ** 31 for p in parts) and sum(p["size"] for p in parts) == model["size"]
          and not any(f.get("url") for f in entry["files"]))
else:
    check("before the copy is published the catalog names the maker's page, at the pinned commit",
          entry["release"] == "" and sources["groups"]["hy-mt3-7b-small"]["revision"] in weights.get("url", ""), weights)
head = read(M, "models-8-license-head.txt").decode()
check("the note before the license says who made the model, who changed it and how, and names both pages, the commit and the sum",
      all(t in head for t in ("by Tencent", "Changed: mradermacher", "IQ3_XXS", "Apache License 2.0", "huggingface.co/tencent/Hy-MT3-7B",
                              "huggingface.co/mradermacher/Hy-MT3-7B-i1-GGUF", sources["groups"]["hy-mt3-7b-small"]["revision"], model["sha256"])))

# ---- the script, with a small file in parts of 1000 bytes
with tempfile.TemporaryDirectory(prefix="qb-models8-") as tmp:
    src, out = os.path.join(tmp, "src"), os.path.join(tmp, "out")
    os.makedirs(src)
    data = bytes(i * 7 % 251 for i in range(2500))
    text = b"the license\n"
    small = json.loads(json.dumps(sources))
    small["groups"]["hy-mt3-7b-small"]["files"][0].update(size=len(data), sha256=sha(data))
    small["groups"]["license"]["files"][0].update(size=len(text), sha256=sha(text))

    def run(pins, target):
        for name, content in ((model["path"], data), (license_pin["path"], text), ("pins.json", json.dumps(pins).encode())):
            with open(os.path.join(src, name), "wb") as fh:
                fh.write(content)
        return subprocess.run([sys.executable, "-I", os.path.join(M, "copy-model.py"), os.path.join(src, "pins.json"),
                               os.path.join(M, "models-8-license-head.txt"), src, target, "1000"], capture_output=True, text=True)

    r = run(small, out)
    made = json.loads(read(out, "catalog.json")) if r.returncode == 0 else {"models": [{"files": [{}, {"parts": []}]}]}
    lic, whole = made["models"][0]["files"]
    names = [p["asset"] for p in whole["parts"]]
    check("copy-model.py: three parts of at most 1000 bytes, which joined are the file", r.returncode == 0
          and [p["size"] for p in whole["parts"]] == [1000, 1000, 500] and b"".join(read(out, n) for n in names) == data, r.stderr)
    check("copy-model.py: catalog.json has the size and SHA-256 of every part, of the whole and of the license file",
          bool(names) and all(sha(read(out, p["asset"])) == p["sha256"] for p in whole["parts"]) and whole["sha256"] == sha(data)
          and sha(read(out, lic["asset"])) == lic["sha256"] and made["release"] == "models-8")
    check("copy-model.py: nothing else is written, and the license file is the note and then Tencent's file unchanged",
          bool(names) and sorted(os.listdir(out)) == sorted(names + [lic["asset"], "catalog.json"])
          and read(out, lic["asset"]) == head.encode() + text)
    wrong = json.loads(json.dumps(small))
    wrong["groups"]["hy-mt3-7b-small"]["files"][0]["sha256"] = "0" * 64
    r = run(wrong, os.path.join(tmp, "wrong"))
    check("copy-model.py: a model that differs from its pin fails and gets no catalog.json",
          r.returncode != 0 and not os.path.exists(os.path.join(tmp, "wrong", "catalog.json")), r.stdout)

# ---- the workflow
wf = read(ROOT, ".github", "workflows", "models-8.yml").decode()
top, copy_job = wf.split("\n  copy:\n", 1)
copy_job, publish = copy_job.split("\n  publish:\n", 1)
check("workflow: it runs only by a branch models-8/** and by hand, never for main, a pull request or a schedule",
      "branches: ['models-8/**']" in top and "workflow_dispatch:" in top and "pull_request" not in top and "schedule" not in top)
check("workflow: only the job that publishes may write, and it checks nothing out",
      "contents: read" in top and "contents: write" not in top + copy_job and "contents: write" in publish and "actions/checkout" not in publish)
check("workflow: a file that is there is never replaced (the comment only names --clobber), and it is a pre-release",
      wf.count("--clobber") == 1 and "--prerelease" in publish)
check("workflow: GitHub's sums are compared before catalog.json goes up, which is last",
      0 < publish.index("diff wanted.txt there.txt") < publish.index("out/catalog.json\n", publish.index("diff wanted.txt")))
check("workflow: the release's text names the makers, the license, the commit and the sum",
      all(t in publish for t in ("by Tencent", "mradermacher", "Apache License 2.0", sources["groups"]["hy-mt3-7b-small"]["revision"], model["sha256"])))
check("workflow: every action is pinned to a commit", all(len(line.split("@")[1].split()[0]) == 40 for line in wf.splitlines() if "uses:" in line))

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
