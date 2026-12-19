#!/usr/bin/env python3
"""Suite models6 (0.100.0): the release models-6, the style clips of Read Aloud, offline: the workflow
(.github/workflows/models-6.yml), the step wordings (5 x 5), the presets as points of the grid, the pins, the seed and best-try logic
with made-up clips (a whole run of tools/models/style-clips.py with fake tools), the pack of a language, the summary, the catalog modes
of tools/models/make-catalog.py and the style entries of the program's catalog (resources/ai/models.json).

  python3 -I tests/models6_tests.py
"""
import hashlib
import importlib.util
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
import zipfile

try:
    import yaml   # optional: without it the workflow is checked as text only
except ImportError:
    yaml = None

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
M = os.path.join(ROOT, "tools", "models")
FAILS = 0
COUNT = 0


def check(name, ok, detail=""):
    global FAILS, COUNT
    COUNT += 1
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(path):
    with open(path, encoding="utf-8") as fh:
        return fh.read()


def jload(path):
    return json.loads(read(path))


def module(name, file):
    spec = importlib.util.spec_from_file_location(name, os.path.join(M, file))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


sc = module("style_clips", "style-clips.py")
dv = module("design_voices", "design-voices.py")
wf_path = os.path.join(ROOT, ".github", "workflows", "models-6.yml")
wf_text = read(wf_path)
wf = yaml.safe_load(wf_text) if yaml else None
wf5_text = read(os.path.join(ROOT, ".github", "workflows", "models-5.yml"))
defs6 = jload(os.path.join(M, "models-6.json"))
src6 = jload(os.path.join(M, "models-6-sources.json"))
src5 = jload(os.path.join(M, "models-5-sources.json"))
built_in = jload(os.path.join(ROOT, "resources", "ai", "models.json"))
LANGS = ["en", "de", "es", "fr", "pt", "it", "ru"]
VOICE_IDS = ["female1", "female2", "female3", "male1", "male2", "male3"]

# ---- the step wordings and the grid
check("wording: 5 emotion steps and 5 expression steps, each a different English text",
      sorted(sc.EMOTIONS) == [1, 2, 3, 4, 5] and sorted(sc.EXPRESSIONS) == [1, 2, 3, 4, 5]
      and len(set(sc.EMOTIONS.values())) == 5 and len(set(sc.EXPRESSIONS.values())) == 5
      and all(re.fullmatch(r"[A-Za-z ,.'-]+", t) and len(t.split()) >= 3 for t in list(sc.EMOTIONS.values()) + list(sc.EXPRESSIONS.values())))
check("wording: the ends of the axes say whiny / happy and calm / active, the middle says neutral / even",
      "whiny" in sc.EMOTIONS[1] and "happy" in sc.EMOTIONS[5] and "neutral" in sc.EMOTIONS[3]
      and "calm" in sc.EXPRESSIONS[1] and "active" in sc.EXPRESSIONS[5] and "even" in sc.EXPRESSIONS[3])
check("grid: 25 steps, the middle one (3/3) first, no step twice", len(sc.grid()) == 25 and sc.grid()[0] == (3, 3) and len(set(sc.grid())) == 25)
ins = {sc.instruction(v, e, x) for v in dv.VOICES for e, x in sc.grid()}
check("instruction: 150 different instructions, each the voice's description, then the emotion, then the expression",
      len(ins) == 150 and sc.instruction("male1", 5, 1) == f"{dv.VOICES['male1']}, {sc.EMOTIONS[5]}, {sc.EXPRESSIONS[1]}")
check("voices and texts are those of 0.99.0: six voices, seven languages, the same reference texts",
      sc.VOICES == dv.VOICES and sc.TEXTS == dv.TEXTS and list(sc.VOICES) == VOICE_IDS and sorted(sc.TEXTS) == sorted(LANGS))
check("presets: calm = emotion 3 / expression 1, neutral = 3 / 3, action = 3 / 5", sc.PRESETS == {"calm": (3, 1), "neutral": (3, 3), "action": (3, 5)})
seeds = {sc.seed_for(a, v, e, x) for a in range(3) for v in dv.VOICES for e, x in sc.grid()}
check("seeds: a different one for every try of every clip of every voice, and always the same", len(seeds) == 450 and sc.seed_for(1, "male2", 4, 2) == sc.seed_for(1, "male2", 4, 2))
check("thresholds: a cosine and a word error rate between 0 and 1, three seeds per clip", 0 < sc.SPEAKER_MIN < 1 and 0 < sc.WER_MAX < 1 and sc.SEEDS_PER_CLIP == 3)

# ---- the measures
check("wer: case and punctuation are ignored, one wrong word of four is 0.25, a missing text is 1",
      sc.wer("The cup, of tea.", "the CUP of tea") == 0 and abs(sc.wer("a b c d", "a x c d") - 0.25) < 1e-9 and sc.wer("a b", "") == 1.0
      and sc.wer("Утренний свет!", "утренний свет") == 0 and sc.wer("l'un d'eux", "l un d eux") == 0)
check("cosine: equal vectors 1, orthogonal 0, opposite -1, different lengths or a zero vector none",
      abs(sc.cosine([1, 2, 3], [2, 4, 6]) - 1) < 1e-9 and abs(sc.cosine([1, 0], [0, 1])) < 1e-9 and abs(sc.cosine([1, 0], [-1, 0]) + 1) < 1e-9
      and sc.cosine([1], [1, 2]) is None and sc.cosine([0, 0], [1, 1]) is None and sc.cosine(None, [1]) is None)


def result(passes, cos=None, w=None):
    return {"passes": passes, "cosine": cos, "wer": w}


check("best try: the first try that passes all three checks is used",
      sc.best_try([result(2, 0.9, 0.1), result(3, 0.8, 0.05), result(3, 0.95, 0.0)]) == (1, "pass"))
check("best try: when all fail, the one with most passes, then the highest cosine, then the lowest word error rate",
      sc.best_try([result(1, 0.9, 0.0), result(2, 0.5, 0.3), result(2, 0.6, 0.4)]) == (2, "best-try")
      and sc.best_try([result(2, 0.6, 0.4), result(2, 0.6, 0.1), result(2, 0.6, 0.2)]) == (1, "best-try")
      and sc.best_try([result(0, None, None), result(0, None, None), result(0, None, None)]) == (0, "best-try"))

tmp = tempfile.mkdtemp(prefix="qb-models6-")


def wavfile(path, seconds=8, amp=0.3, rate=24000):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", int(amp * 32767 * math.sin(i * 0.3))) for i in range(int(rate * seconds))))


try:
    # ---- the checks of one try with real files
    wavfile(os.path.join(tmp, "good.wav"))
    wavfile(os.path.join(tmp, "silent.wav"), amp=0.0005)
    text = sc.TEXTS["en"]
    good = sc.evaluate(os.path.join(tmp, "good.wav"), text, text, [1.0, 0.0], [1.0, 0.1])
    check("evaluate: a good clip, the right words and the same speaker pass all three checks", good["passes"] == 3 and good["basic"] and good["speaker"] and good["understood"], good)
    bad = sc.evaluate(os.path.join(tmp, "silent.wav"), text, "nothing like it", [0.0, 1.0], [1.0, 0.0])
    check("evaluate: a silent clip, other words and another speaker fail all three", bad["passes"] == 0 and "silent" in bad["basic_reason"] and bad["wer"] > sc.WER_MAX, bad)
    gone = sc.evaluate(os.path.join(tmp, "none.wav"), text, None, None, [1.0])
    check("evaluate: a clip that was not made, without an embedding or a transcript, fails without a stop", gone["passes"] == 0 and gone["basic_reason"] == "was not made" and gone["cosine"] is None and gone["wer"] is None)
    ref = sc.evaluate(os.path.join(tmp, "good.wav"), text, text, None, None, reference=True)
    check("evaluate: the middle clip is the reference, its cosine is 1", ref["cosine"] == 1.0 and ref["passes"] == 3)

    # ---- a whole run of make with fake tools
    class Fake:
        """synth writes sine clips (a clip in `silent` is silent in the tries listed), embed returns the vectors of `emb`, transcribe the text."""

        def __init__(self):
            self.calls = []
            self.silent = {}        # clip name -> set of tries (1-based) that are silent
            self.never = set()      # clip names that are never made
            self.cos = {}           # clip name -> {try: cosine with the reference}
            self.heard = {}         # clip name -> {try: transcript}
            self.round = 0

        def synth(self, lang, rows, out_dir):
            self.calls.append([r[0] for r in rows])
            try_no = int(os.path.basename(out_dir)[3:])
            for name, seed, instr, txt in rows:
                assert txt == sc.TEXTS[lang] and instr.startswith(dv.VOICES[name.split("-")[0]])
                if name in self.never:
                    continue
                wavfile(os.path.join(out_dir, name + ".wav"), amp=0.0005 if try_no in self.silent.get(name, ()) else 0.3, seconds=6)

        def _try(self, path):
            return int(os.path.basename(os.path.dirname(path))[3:])

        def embed(self, paths):
            out = {}
            for p in paths:
                if not os.path.isfile(p):
                    continue
                name = os.path.basename(p)[:-4]
                c = self.cos.get(name, {}).get(self._try(p), 0.95) if name != "female1-e3x3" else 1.0
                out[p] = [c, math.sqrt(max(0.0, 1 - c * c))]   # the angle to the reference [1, 0]
            return out

        def transcribe(self, lang, path):
            name = os.path.basename(path)[:-4]
            return self.heard.get(name, {}).get(self._try(path), sc.TEXTS[lang])

    fake = Fake()
    out1 = os.path.join(tmp, "run1")
    os.makedirs(out1)
    missing = sc.make("en", "female1", fake, out1)
    rows = [ln.split("\t") for ln in read(os.path.join(out1, "clips-en-female1.tsv")).splitlines()]
    check("make: 25 clips, all pass at the first try; one round made the middle clip alone, then one round the other 24",
          missing == 0 and len(rows) == 26 and rows[0] == sc.TSV_COLUMNS and all(r[8] == "pass" and r[5] == "1" for r in rows[1:])
          and fake.calls[0] == ["female1-e3x3"] and len(fake.calls) == 2 and len(fake.calls[1]) == 24 and "female1-e3x3" not in fake.calls[1], (fake.calls[:1], len(fake.calls)))
    check("make: the 25 clips are in clips/ with the grid's names, the log has every value, the middle clip has cosine 1",
          sorted(os.listdir(os.path.join(out1, "clips"))) == sorted(sc.clip_name("female1", e, x) + ".wav" for e, x in sc.grid())
          and rows[1][:5] == ["en", "female1", "3", "3", "female1-e3x3.wav"] and rows[1][12] == "1.0000" and rows[1][13] == "ok" and rows[1][15] == "ok")

    # a clip silent at the first try passes at the second; a clip that never passes uses its best try; a clip never made is counted
    fake = Fake()
    fake.silent["female1-e1x1"] = {1}
    fake.cos["female1-e5x5"] = {1: 0.30, 2: 0.55, 3: 0.40}          # the speaker check fails three times; the best cosine is the second try
    fake.heard["female1-e2x4"] = {1: "garbled", 2: "garbled", 3: "garbled"}
    fake.cos["female1-e4x2"] = {1: 0.2, 2: 0.2, 3: 0.2}
    fake.heard["female1-e4x2"] = {1: "x", 2: "y", 3: text}          # try 3 is understood (2 checks), the others pass only the basic check
    fake.silent["female1-e3x3"] = {1}                                 # the reference: silent at the first try
    out2 = os.path.join(tmp, "run2")
    os.makedirs(out2)
    missing = sc.make("en", "female1", fake, out2)
    ch = {r[4]: r for r in (ln.split("\t") for ln in read(os.path.join(out2, "clips-en-female1.tsv")).splitlines()[1:])}
    tr = [ln.split("\t") for ln in read(os.path.join(out2, "tries-en-female1.tsv")).splitlines()[1:]]
    check("make: the middle clip is made again (a silent first try), a clip silent at the first try is made again with another seed",
          fake.calls[0] == ["female1-e3x3"] and fake.calls[1] == ["female1-e3x3"] and ch["female1-e3x3.wav"][5] == "2"
          and ch["female1-e1x1.wav"][5] == "2" and ch["female1-e1x1.wav"][8] == "pass" and ch["female1-e1x1.wav"][6] == str(sc.seed_for(1, "female1", 1, 1)), ch["female1-e1x1.wav"])
    check("make: a clip that fails the speaker check three times is used anyway: the try with the highest cosine, marked best-try, the job does not fail",
          missing == 0 and ch["female1-e5x5.wav"][8] == "best-try" and ch["female1-e5x5.wav"][5] == "2" and ch["female1-e5x5.wav"][7] == "3"
          and ch["female1-e5x5.wav"][12] == "0.5500" and ch["female1-e5x5.wav"][13] == "FAIL")
    check("make: a clip that is not understood three times is used anyway (cosine passes, words fail)", ch["female1-e2x4.wav"][8] == "best-try" and ch["female1-e2x4.wav"][15] == "FAIL" and ch["female1-e2x4.wav"][16] == "2")
    check("make: best try ranks passes first: the only try with two passes beats tries with one",
          ch["female1-e4x2.wav"][5] == "3" and ch["female1-e4x2.wav"][16] == "2" and ch["female1-e4x2.wav"][8] == "best-try")
    check("make: the tries log has every try (3 for a failed clip, 1 for a passed one) and marks the chosen one",
          sum(1 for r in tr if r[4] == "female1-e5x5.wav") == 3 and sum(1 for r in tr if r[4] == "female1-e5x5.wav" and r[8] == "chosen") == 1
          and sum(1 for r in tr if r[4] == "female1-e2x2.wav") == 1 and len(tr) == 33, len(tr))
    fake = Fake()
    fake.never.add("female1-e1x5")
    out3 = os.path.join(tmp, "run3")
    os.makedirs(out3)
    missing = sc.make("de", "female1", fake, out3)
    check("make: a clip that no try made is counted as missing (the logs are written, the run reports it)", missing == 1 and os.path.isfile(os.path.join(out3, "clips-de-female1.tsv")) and not os.path.exists(os.path.join(out3, "clips", "female1-e1x5.wav")))
    fake = Fake()
    fake.never.add("female1-e3x3")
    try:
        sc.make("en", "female1", fake, os.path.join(tmp, "run4"))
        stopped = False
    except SystemExit as e:
        stopped = "speaker check cannot be made" in str(e)
    check("make: without a middle clip the speaker check cannot be made and the run stops with that reason", stopped)

    # ---- the pack of a language
    clipsdir = os.path.join(tmp, "allclips")
    for v in VOICE_IDS:
        for e, x in sc.grid():
            wavfile(os.path.join(clipsdir, v, sc.clip_name(v, e, x) + ".wav"), seconds=0.05)
    packs = os.path.join(tmp, "packs")
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "style-clips.py"), "pack", "fr", clipsdir, packs], capture_output=True, text=True)
    zp = os.path.join(packs, "read-aloud-styles-fr.zip")
    names = zipfile.ZipFile(zp).namelist() if r.returncode == 0 else []
    idx = json.loads(zipfile.ZipFile(zp).read("styles.json")) if r.returncode == 0 else {}
    check("pack: one zip with 6 voices x 25 clips and styles.json",
          r.returncode == 0 and len(names) == 151 and "styles.json" in names and "male3-e5x1.wav" in names, r.stdout + r.stderr)
    check("pack: styles.json lists 150 clips with voice, emotion, expression and file, and the reference text, model and license",
          len(idx.get("clips", [])) == 150 and all(set(c) == {"voice", "emotion", "expression", "file"} and c["file"] == f"{c['voice']}-e{c['emotion']}x{c['expression']}.wav" and c["file"] in names for c in idx.get("clips", []))
          and idx.get("language") == "fr" and idx.get("text") == dv.TEXTS["fr"] and idx.get("modelLicense") == "Apache-2.0" and "no real person's voice" in idx.get("note", "")
          and idx.get("emotions", {}).get("1") == sc.EMOTIONS[1] and idx.get("expressions", {}).get("5") == sc.EXPRESSIONS[5])
    check("pack: the built-in styles are points of the grid: calm 3/1, neutral 3/3, action 3/5",
          idx.get("presets") == {"calm": {"emotion": 3, "expression": 1}, "neutral": {"emotion": 3, "expression": 3}, "action": {"emotion": 3, "expression": 5}})
    os.remove(os.path.join(clipsdir, "male2", "male2-e2x2.wav"))
    r2 = subprocess.run([sys.executable, "-I", os.path.join(M, "style-clips.py"), "pack", "fr", clipsdir, os.path.join(tmp, "packs2")], capture_output=True, text=True)
    check("pack: a missing clip stops it", r2.returncode != 0 and "missing" in r2.stdout + r2.stderr)

    # ---- the summary names the weakest clips
    summ_dir = os.path.join(tmp, "summ")
    os.makedirs(summ_dir)
    with open(os.path.join(summ_dir, "clips-en-male1.tsv"), "w", encoding="utf-8") as f:
        f.write("\t".join(sc.TSV_COLUMNS) + "\n")
        for k, (e, x) in enumerate(sc.grid()):
            cos, w = (1.0, 0.0) if (e, x) == (3, 3) else (0.9 - 0.01 * k, 0.01 * k)
            row = sc.log_row("en", "male1", e, x, 1, 0, 1, "pass" if k < 20 else "best-try", {"seconds": 8, "rms": 0.1, "basic": True, "basic_reason": "", "cosine": cos, "speaker": True, "wer": w, "understood": True, "passes": 3, "transcript": "t"})
            f.write("\t".join(row) + "\n")
    s = sc.summary([summ_dir])
    check("summary: the weakest clips per voice (lowest cosine, highest word error rate) and how many use a best try",
          "| en | male1 |" in s and "male1-e5x5 0.660" in s and "male1-e5x5 0.240" in s and "5 use the best try" in s and "median" in s, s)

    # ---- the catalog modes
    zips = os.path.join(tmp, "zips")
    os.makedirs(zips)
    for l in LANGS:
        with open(os.path.join(zips, f"read-aloud-styles-{l}.zip"), "wb") as f:
            f.write(b"PK" + l.encode() * 40)
    cat6 = os.path.join(tmp, "catalog6.json")
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "make-catalog.py"), "styles", zips, cat6], capture_output=True, text=True)
    c6 = jload(cat6) if r.returncode == 0 else {"models": []}
    check("make-catalog styles: the catalog of models-6 holds the seven packs with their size and SHA-256 measured",
          r.returncode == 0 and c6["release"] == "models-6" and c6["format"] == 1 and [m["id"] for m in c6["models"]] == [f"styles-{l}" for l in LANGS]
          and all(m["files"][0]["size"] == 2 + 40 * len(l) and m["files"][0]["sha256"] == hashlib.sha256(b"PK" + l.encode() * 40).hexdigest() for m, l in zip(c6["models"], LANGS)), r.stderr)
    os.remove(os.path.join(zips, "read-aloud-styles-ru.zip"))
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "make-catalog.py"), "styles", zips, os.path.join(tmp, "x.json")], capture_output=True, text=True)
    check("make-catalog styles: with a pack missing it stops", r.returncode != 0)
    mj = os.path.join(tmp, "models.json")
    shutil.copy(os.path.join(ROOT, "resources", "ai", "models.json"), mj)
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "make-catalog.py"), "styles-json", mj, "--catalog", cat6], capture_output=True, text=True)
    filled = jload(mj) if r.returncode == 0 else {"models": []}
    st = {m["id"]: m for m in filled["models"] if "stylepack" in m["kinds"]}
    check("make-catalog styles-json: the packs' size and SHA-256 are filled into the entries styles-en and styles-de (the program's languages, 0.108.0); the other entries stay as they were",
          r.returncode == 0 and sorted(st) == ["styles-de", "styles-en"] and all(st[m["id"]]["files"][0]["sha256"] == m["files"][0]["sha256"] and st[m["id"]]["files"][0]["size"] == m["files"][0]["size"] for m in c6["models"] if m["id"] in st)
          and [m for m in filled["models"] if "stylepack" not in m["kinds"]] == [m for m in built_in["models"] if "stylepack" not in m["kinds"]] and len(filled["models"]) == len(built_in["models"]), r.stderr)
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "make-catalog.py"), "models-json", mj, "--catalog", os.path.join(M, "models-5-catalog.json")], capture_output=True, text=True)
    check("make-catalog models-json: writing the entries of models-5 keeps the style packs that are in the file", r.returncode == 0 and jload(mj) == filled, r.stderr)
    r = subprocess.run([sys.executable, "-I", os.path.join(M, "make-catalog.py"), "styles-json", mj, "--catalog", os.path.join(M, "models-5-catalog.json")], capture_output=True, text=True)
    check("make-catalog styles-json: the catalog of another release is refused", r.returncode != 0 and "models-5" in r.stdout + r.stderr)
finally:
    shutil.rmtree(tmp, ignore_errors=True)

# ---- the program's catalog: the style packs of English and German (0.108.0; the release models-6 keeps the seven)
sp = [m for m in built_in["models"] if "stylepack" in m["kinds"]]
check("models.json: the entries styles-en and styles-de of the kind stylepack (no \"tts\" model, no voice pack), release models-6, one zip each",
      [m["id"] for m in sp] == ["styles-en", "styles-de"] and all(m["kinds"] == ["stylepack"] and m["release"] == "models-6" and m["languages"] == [m["id"][7:]]
                                                                   and [f["asset"] for f in m["files"]] == [f"read-aloud-styles-{m['id'][7:]}.zip"] and m["engine"] == "" for m in sp))
check("models.json: a style pack is either not published yet (size 0, no SHA-256: after the run they are filled in) or measured (size and 64 hex)",
      all((f["size"] == 0 and f["sha256"] == "") or (f["size"] > 0 and re.fullmatch(r"[0-9a-f]{64}", f["sha256"])) for m in sp for f in m["files"]))
check("models.json: the style entries are the definitions of models-6.json of English and German (same ids and assets)",
      [(m["id"], [f["asset"] for f in m["files"]]) for m in defs6["models"] if m["languages"][0] in ("en", "de")] == [(m["id"], [f["asset"] for f in m["files"]]) for m in sp] and defs6["release"] == "models-6")

# ---- the pins
g = src6["groups"]
check("pins: groups for VoiceDesign, Base (speaker) and whisper", sorted(g) == ["qwen-base-speaker", "qwen-voicedesign", "whisper-large-v3-turbo-q8"])
w = g["whisper-large-v3-turbo-q8"]
check("pins: the whisper model is ggml-large-v3-turbo-q8_0.bin of ggerganov/whisper.cpp, 874,188,075 bytes, SHA-256 317eb69c...259a1, at a commit",
      w["repo"] == "ggerganov/whisper.cpp" and re.fullmatch(r"[0-9a-f]{40}", w["revision"]) and len(w["files"]) == 1 and w["files"][0]["path"] == "ggml-large-v3-turbo-q8_0.bin"
      and w["files"][0]["size"] == 874188075 and w["files"][0]["sha256"] == "317eb69c11673c9de1e1f0d459b253999804ec71ac4c23c17ecf5fbe24e259a1")
q5 = {f["path"]: f for f in src5["groups"]["qwen"]["files"]}
check("pins: the Qwen files are the pins of models-5 (same repository, commit, size and SHA-256); the Base group has the 1.7B talker and the tokenizer",
      g["qwen-voicedesign"] == src5["groups"]["qwen-voicedesign"] and g["qwen-base-speaker"]["repo"] == src5["groups"]["qwen"]["repo"] and g["qwen-base-speaker"]["revision"] == src5["groups"]["qwen"]["revision"]
      and g["qwen-base-speaker"]["files"] == [q5["qwen-talker-1.7b-base-Q8_0.gguf"], q5["qwen-tokenizer-12hz-Q8_0.gguf"]])
check("pins: whisper.cpp's command line is built at the pin of tools/get-whisper.sh (tag and commit)",
      all(x in read(os.path.join(ROOT, "tools", "get-whisper.sh")) for x in ("TAG=v1.9.5", "COMMIT=d1be6fde11ac6e0407606b4e42fe72d34add8037"))
      and "WHISPER_TAG: v1.9.5" in wf_text and "WHISPER_COMMIT: d1be6fde11ac6e0407606b4e42fe72d34add8037" in wf_text)

# ---- the workflow
check("workflow: is valid YAML" + ("" if yaml else " (not checked: no PyYAML here)"), yaml is None or isinstance(wf, dict))
head = wf_text.split("\njobs:\n", 1)[0]
jobs = re.findall(r"^  ([a-z-]+):\n", wf_text.split("\njobs:\n", 1)[1], re.M)
# (2026-12-17, the user: in the Android line nothing runs by itself)
check("workflow: runs by hand only",
      "workflow_dispatch:" in head and len(re.findall(r"^  (push|workflow_dispatch|pull_request|schedule):", head, re.M)) == 1)
check("workflow: contents: read at the top, contents: write only in the job publish",
      "\npermissions:\n  contents: read\n" in head and wf_text.count("contents: write") == 1 and wf_text.index("contents: write") > wf_text.index("\n  publish:\n"))
check("workflow: the jobs are state, clips, collect and publish", jobs == ["state", "clips", "collect", "publish"], jobs)
cj = wf_text.split("\n  clips:\n", 1)[1].split("\n  collect:\n", 1)[0]
check("workflow clips: language x voice = 42 jobs, 20 at a time, 300 minutes each, the others keep going when one fails",
      "lang: [en, de, es, fr, pt, it, ru]" in cj and "voice: [female1, female2, female3, male1, male2, male3]" in cj and "max-parallel: 20" in cj
      and "timeout-minutes: 300" in cj and "fail-fast: false" in cj)
check("workflow clips: the repository guard, the pinned engine, the tool built against the engine's headers, 25 clips per job",
      "github.repository == 'Shelin-boop/Quillbinder_Collection'" in cj and "get-ai-engine.sh" in cj and "-I build/ai-engine/include tools/models/style-clips.cpp" in cj
      and "style-clips.py make ${{ matrix.lang }} ${{ matrix.voice }}" in cj)
check("workflow clips: the models come from the pinned groups, the whisper model is kept with actions/cache and checked by size and SHA-256 (fetch-hf)",
      all(f"fetch-hf.py tools/models/models-6-sources.json {x}" in cj for x in ("qwen-voicedesign src", "qwen-base-speaker src", "whisper-large-v3-turbo-q8 whisper-model"))
      and "path: whisper-model" in cj and "actions/cache@" in cj and "whisper-model-large-v3-turbo-q8_0-317eb69c11673c9d" in cj)
check("workflow clips: whisper.cpp's command line is built only without the cache, at the pinned commit", "whisper-cli-${{ env.WHISPER_COMMIT }}" in cj and "--target whisper-cli" in cj and "rev-parse HEAD)\" = \"$WHISPER_COMMIT\"" in cj and "cache-hit != 'true'" in cj)
check("workflow clips: the logs and clips are uploaded even when a step failed (always)", cj.count("if: always()") >= 3)
pj = wf_text.split("\n  publish:\n", 1)[1]
check("workflow publish: no checkout, nothing built, a pre-release 'not for downloading', never clobbers, catalog.json last, does nothing when it is there",
      "actions/checkout" not in pj and "--prerelease" in pj and "not for downloading" in pj and "--clobber" not in wf_text.replace("# no --clobber", "")
      and pj.rindex("out/catalog.json") > pj.rindex('gh release upload "$RELEASE_TAG" "out/$f"') and "grep -qxF catalog.json" in pj and "RELEASE_TAG: models-6" in wf_text)
check("workflow publish: its summary step prints the weakest clips", "cat out/weakest.md >> \"$GITHUB_STEP_SUMMARY\"" in pj)
check("workflow collect: seven zips, the merged logs, the catalog, the weakest clips; the job has no write permission and runs only when every clip job succeeded",
      "style-clips.py pack" in wf_text and "make-catalog.py styles out out/catalog.json" in wf_text and "style-clips.py summary built > out/weakest.md" in wf_text
      and "needs.clips.result == 'success'" in wf_text.split("\n  collect:\n", 1)[1].split("\n  publish:\n", 1)[0] and "for l in en de es fr pt it ru" in wf_text
      and "contents: write" not in wf_text.split("\n  collect:\n", 1)[1].split("\n  publish:\n", 1)[0])
other_wf = "".join(read(os.path.join(ROOT, ".github", "workflows", f)) for f in sorted(os.listdir(os.path.join(ROOT, ".github", "workflows"))) if f != "models-6.yml" and f.endswith(".yml"))
check("workflow: every action is pinned by a commit that another workflow of the repository uses too",
      all(re.fullmatch(r"[0-9a-f]{40}", m) for m in re.findall(r"uses: [^@\s]+@(\S+)", wf_text))
      and all(a in other_wf for a in set(re.findall(r"uses: ([^@\s]+@[0-9a-f]{40})", wf_text))))
check("no Kokoro in the definitions and in the program's catalog (0.102.0)", not any("kokoro" in m["id"] for m in defs6["models"]) and not any("kokoro" in m["id"] for m in built_in["models"]))
check("models-5 stays as it was: its release and workflow do not mention models-6, its voices job is still there",
      "models-6" not in wf5_text and "RELEASE_TAG: models-5" in wf5_text and "tools/models/design-voices.py make" in wf5_text and "style-clips" not in wf5_text)

# ---- the scripts
for f in ("style-clips.py", "make-catalog.py"):
    r = subprocess.run([sys.executable, "-I", "-c", f"import ast,sys; ast.parse(open(sys.argv[1], encoding='utf-8').read())", os.path.join(M, f)], capture_output=True, text=True)
    check(f"{f} is valid Python", r.returncode == 0, r.stderr)
cpp = read(os.path.join(M, "style-clips.cpp"))
check("style-clips.cpp: modes synth (VoiceDesign, seed per clip) and embed (Base model, qt_extract_voice_ref, ref_spk_emb); no program header",
      '"synth"' in cpp and '"embed"' in cpp and "qt_extract_voice_ref" in cpp and "ref_spk_emb" in cpp and '"voice_design"' in cpp and '"base"' in cpp and '#include "qwen.h"' in cpp and "src/" not in cpp)
inc = os.path.join(os.path.dirname(ROOT), "quillbinder_collection", "build", "ai-engine", "include")
hdr = next((p for p in (inc, os.path.join(ROOT, "build", "ai-engine", "include")) if os.path.isfile(os.path.join(p, "qwen.h"))), None)
gpp = shutil.which("g++")
if hdr and gpp:
    r = subprocess.run([gpp, "-std=c++17", "-fsyntax-only", "-Wall", "-Wextra", "-I", hdr, os.path.join(M, "style-clips.cpp")], capture_output=True, text=True)
    check("style-clips.cpp compiles against the engine's headers", r.returncode == 0 and "warning" not in r.stderr, r.stderr[-600:])
else:
    check("style-clips.cpp compiles against the engine's headers (skipped: the engine pack is not in this tree)", True)

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
