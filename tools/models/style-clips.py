#!/usr/bin/env python3
"""The style clips of Read Aloud (the jobs of .github/workflows/models-6.yml, 0.100.0).

  style-clips.py make <language> <voice> <style-clips binary> <voicedesign talker.gguf> <base talker.gguf> <tokenizer.gguf>
                      <whisper-cli> <whisper model> <out dir>
      designs the 25 clips of one voice in one language with Qwen3-TTS VoiceDesign: 5 emotion steps (1 whiny ... 3 neutral ...
      5 happy) x 5 expression steps (1 calm ... 3 even ... 5 active). The middle clip (3/3) is made first; every other clip is
      compared with it. Three checks for each clip: the clip check of design-voices.py (length, not silent, no clipping), the speaker check (cosine of the
      speaker embedding with the middle clip's, Base model, tools/models/style-clips.cpp) and the understanding check (whisper.cpp
      transcribes the clip; word error rate against the reference text). A clip is made with up to three seeds; the first try that
      passes all checks is used; when all three fail, the best try is used anyway (passes most checks, then the highest cosine, then
      the lowest word error rate): a clip that fails its checks never fails the job. Writes <out dir>/clips/<voice>-e<E>x<X>.wav,
      <out dir>/clips-<language>-<voice>.tsv (the chosen try of every clip) and tries-<language>-<voice>.tsv (every try, every value).
  style-clips.py pack <language> <dir with the clips of the six voices> <out dir>
      writes <out dir>/read-aloud-styles-<language>.zip: 6 voices x 25 clips and styles.json (voice, emotion, expression, file; the
      built-in presets calm, neutral and action as points of the grid).
  style-clips.py summary <dir>...
      the weakest clips per voice (lowest cosine, highest word error rate) from the clips-*.tsv files below the folders, as Markdown.
  style-clips.py check <wav file>...
      the clip check alone.

The voices, the languages and their reference texts are those of design-voices.py (0.99.0). The voices are made from
descriptions only: no real person's voice, no recording of anyone.
"""
import array
import importlib.util
import json
import os
import re
import statistics
import subprocess
import sys
import unicodedata
import wave
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))


def _design_voices():
    spec = importlib.util.spec_from_file_location("design_voices", os.path.join(HERE, "design-voices.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


DV = _design_voices()
VOICES, TEXTS, LANGUAGE_NAMES = DV.VOICES, DV.TEXTS, DV.LANGUAGE_NAMES
MODEL = DV.MODEL

# The wording of each step, English (VoiceDesign takes "voice description, style description"); a clip's instruction is the
# voice's description, then the emotion step, then the expression step.
EMOTIONS = {
    1: "whiny, plaintive and complaining, a tearful sulking tone",
    2: "slightly mournful and discontented, a little sad and grumbling",
    3: "neutral emotion, no particular feeling",
    4: "pleasant and warm, mildly cheerful",
    5: "happy, joyful and bright, smiling while speaking",
}
EXPRESSIONS = {
    1: "very calm and soothing, soft, slow relaxed pace, flat even dynamics",
    2: "relaxed and gentle, slightly slow, little variation",
    3: "natural even pacing, neutral narration",
    4: "lively and expressive, somewhat quicker, varied pitch",
    5: "highly active and animated, fast pace, strongly varied pitch and emphasis, energetic",
}
STEPS = (1, 2, 3, 4, 5)
MIDDLE = (3, 3)
# the built-in styles of 0.99.0 as points of the grid (emotion, expression)
PRESETS = {"calm": (3, 1), "neutral": (3, 3), "action": (3, 5)}

SEEDS_PER_CLIP = 3
# Thresholds. Guesses made before the first run (nothing was measured yet): every value of every try is in the TSV logs, so the
# first run shows how they fall and these numbers are tuned from it. They only decide which try is used (the first that passes
# all three checks, else the best), never whether the job fails.
SPEAKER_MIN = 0.70    # cosine with the voice's middle clip: the same speaker in another mood stays well above two different voices
WER_MAX = 0.20        # of the reference words (case and punctuation ignored): the speech is understood; a skipped or repeated half sentence is not

TSV_COLUMNS = ["language", "voice", "emotion", "expression", "file", "try", "seed", "tries", "mode", "seconds", "rms", "basic",
               "cosine", "speaker", "wer", "understood", "passes", "basic_reason", "transcript"]


def clip_name(voice, emotion, expression):
    return f"{voice}-e{emotion}x{expression}"


def grid():
    """The 25 steps, the middle one first, the rest by emotion then expression."""
    rest = [(e, x) for e in STEPS for x in STEPS if (e, x) != MIDDLE]
    return [MIDDLE] + rest


def instruction(voice, emotion, expression):
    return f"{VOICES[voice]}, {EMOTIONS[emotion]}, {EXPRESSIONS[expression]}"


def seed_for(attempt, voice, emotion, expression):
    """Different for every try, voice and clip, and the same in a run again."""
    return (attempt + 1) * 100000 + list(VOICES).index(voice) * 1000 + emotion * 10 + expression


# ---- the checks

def wav_stats(path):
    """(seconds, rms of full scale) of a mono 16 bit WAV file, or (0.0, 0.0) when it cannot be read."""
    try:
        with wave.open(path, "rb") as w:
            n, rate, width, ch = w.getnframes(), w.getframerate(), w.getsampwidth(), w.getnchannels()
            raw = w.readframes(n)
    except (wave.Error, EOFError, OSError):
        return 0.0, 0.0
    if width != 2 or ch != 1 or n == 0:
        return n / rate if rate else 0.0, 0.0
    s = array.array("h")
    s.frombytes(raw)
    if sys.byteorder == "big":
        s.byteswap()
    return n / rate, (sum(x * x for x in s) / len(s)) ** 0.5 / 32768.0


def words(text):
    """The words of a text for the comparison: case folded, everything that is no letter, digit or mark taken as a space."""
    t = unicodedata.normalize("NFKC", text).casefold()
    t = "".join(c if unicodedata.category(c)[0] in "LNM" else " " for c in t)
    return t.split()


def wer(reference, hypothesis):
    """Word error rate: the edit distance of the word lists divided by the number of reference words."""
    r, h = words(reference), words(hypothesis)
    if not r:
        return 0.0 if not h else 1.0
    prev = list(range(len(h) + 1))
    for i, rw in enumerate(r, 1):
        cur = [i]
        for j, hw in enumerate(h, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (rw != hw)))
        prev = cur
    return prev[-1] / len(r)


def cosine(a, b):
    if not a or not b or len(a) != len(b):
        return None
    dot = sum(x * y for x, y in zip(a, b))
    na, nb = sum(x * x for x in a) ** 0.5, sum(y * y for y in b) ** 0.5
    return dot / (na * nb) if na > 0 and nb > 0 else None


def evaluate(path, text, transcript, emb, ref_emb, reference=False):
    """All values of one try. A missing clip, embedding or transcript counts as a failed check, never as a stop."""
    made = path is not None and os.path.isfile(path)
    why = DV.clip_problem(path) if made else "was not made"
    secs, rms = wav_stats(path) if made else (0.0, 0.0)
    cos = 1.0 if reference else cosine(emb, ref_emb)
    w = wer(text, transcript) if transcript is not None else None
    r = {"seconds": secs, "rms": rms, "basic": why is None, "basic_reason": why or "", "cosine": cos, "wer": w,
         "speaker": cos is not None and cos >= SPEAKER_MIN, "understood": w is not None and w <= WER_MAX,
         "transcript": transcript or "", "path": path}
    r["passes"] = int(r["basic"]) + int(r["speaker"]) + int(r["understood"])
    return r


def rank_key(r):
    """Better is larger: passes most checks, then the highest cosine, then the lowest word error rate."""
    return (r["passes"], -1.0 if r["cosine"] is None else r["cosine"], -(1.0 if r["wer"] is None else r["wer"]))


def best_try(tries):
    """(index, mode) of the try to use: the first that passes all three checks ("pass"), else the best one ("best-try")."""
    for i, r in enumerate(tries):
        if r["passes"] == 3:
            return i, "pass"
    best = 0
    for i, r in enumerate(tries):
        if rank_key(r) > rank_key(tries[best]):
            best = i
    return best, "best-try"


# ---- the tools

class Tools:
    """The three programs of a job: the designing tool (synth, embed) and whisper.cpp's command line."""

    def __init__(self, binary, voicedesign, base, tokenizer, whisper_cli, whisper_model):
        self.binary, self.voicedesign, self.base, self.tokenizer = binary, voicedesign, base, tokenizer
        self.whisper_cli, self.whisper_model = whisper_cli, whisper_model

    def synth(self, lang, rows, out_dir):
        """rows: (name, seed, instruction, text); writes <out_dir>/<name>.wav. A clip that was not made is simply not there."""
        os.makedirs(out_dir, exist_ok=True)
        lst = os.path.join(out_dir, "list.tsv")
        with open(lst, "w", encoding="utf-8") as f:
            for name, seed, instr, text in rows:
                f.write(f"{name}\t{seed}\t{instr}\t{text}\n")
        subprocess.run([self.binary, "synth", self.voicedesign, self.tokenizer, LANGUAGE_NAMES[lang], lst, out_dir], check=False, timeout=4 * 3600)

    def embed(self, paths):
        """{path: [floats]} of the speaker embeddings (the Base model); a file without one is not in it."""
        paths = [p for p in paths if os.path.isfile(p)]
        if not paths:
            return {}
        d = os.path.dirname(paths[0])
        lst, tsv = os.path.join(d, "embed-list.txt"), os.path.join(d, "embed.tsv")
        with open(lst, "w", encoding="utf-8") as f:
            f.write("\n".join(paths) + "\n")
        if os.path.exists(tsv):
            os.remove(tsv)
        subprocess.run([self.binary, "embed", self.base, self.tokenizer, lst, tsv], check=False, timeout=2 * 3600)
        out = {}
        if os.path.isfile(tsv):
            with open(tsv, encoding="utf-8") as f:
                for line in f:
                    p = line.rstrip("\n").split("\t")
                    if len(p) == 3 and len(p[2].split()) == int(p[1]):
                        out[p[0]] = [float(v) for v in p[2].split()]
        return out

    def transcribe(self, lang, path):
        """The text whisper.cpp hears in the clip, or None when it gave none."""
        base = path[:-4] + ".whisper"
        if os.path.exists(base + ".txt"):
            os.remove(base + ".txt")
        subprocess.run([self.whisper_cli, "-m", self.whisper_model, "-f", path, "-l", lang, "-nt", "-np", "-nf", "-otxt", "-of", base,
                        "-t", str(os.cpu_count() or 4)], check=False, timeout=3600, stdout=subprocess.DEVNULL)
        if not os.path.isfile(base + ".txt"):
            return None
        with open(base + ".txt", encoding="utf-8") as f:
            return " ".join(f.read().split())


# ---- one voice

def log_row(lang, voice, e, x, n_tries, idx, seed, mode, r):
    def f(v, fmt):
        return "" if v is None else format(v, fmt)
    return [lang, voice, str(e), str(x), clip_name(voice, e, x) + ".wav", str(idx + 1), str(seed), str(n_tries), mode,
            f"{r['seconds']:.2f}", f"{r['rms']:.4f}", "ok" if r["basic"] else "FAIL", f(r["cosine"], ".4f"),
            "ok" if r["speaker"] else "FAIL", f(r["wer"], ".4f"), "ok" if r["understood"] else "FAIL", str(r["passes"]),
            r["basic_reason"], re.sub(r"\s+", " ", r["transcript"])]


def make(lang, voice, tools, out):
    """One voice, 25 clips. Returns the number of clips that are not there at all (0 for a good run)."""
    text = TEXTS[lang]
    work = os.path.join(out, "work")
    clips_dir = os.path.join(out, "clips")
    os.makedirs(clips_dir, exist_ok=True)
    tries = {}   # (e, x) -> [result, ...]
    seeds = {}

    def attempt_dir(a):
        return os.path.join(work, f"try{a + 1}")

    def run_round(a, steps):
        rows = []
        for e, x in steps:
            seeds[(e, x, a)] = seed_for(a, voice, e, x)
            rows.append((clip_name(voice, e, x), seeds[(e, x, a)], instruction(voice, e, x), text))
        tools.synth(lang, rows, attempt_dir(a))
        return {(e, x): os.path.join(attempt_dir(a), clip_name(voice, e, x) + ".wav") for e, x in steps}

    # 1. the middle clip: made first, the reference of the speaker check (a cosine of 1 with itself)
    ref_emb = None
    mid = MIDDLE
    for a in range(SEEDS_PER_CLIP):
        path = run_round(a, [mid])[mid]
        heard = tools.transcribe(lang, path) if os.path.isfile(path) else None
        r = evaluate(path, text, heard, None, None, reference=True)
        tries.setdefault(mid, []).append(r)
        print(f"{lang} {voice} {clip_name(voice, *mid)} try {a + 1}: basic {r['basic_reason'] or 'ok'}, wer {r['wer']}, passes {r['passes']}", flush=True)
        if r["passes"] == 3:
            break
    i, _ = best_try(tries[mid])
    chosen_mid = tries[mid][i]["path"]
    if chosen_mid and os.path.isfile(chosen_mid):
        ref_emb = tools.embed([chosen_mid]).get(chosen_mid)
    if ref_emb is None:
        sys.exit(f"{lang} {voice}: no middle clip or no speaker embedding of it: the speaker check cannot be made")

    # 2. the other 24 clips: up to three rounds, each remakes only the clips that did not pass yet
    pending = [s for s in grid() if s != mid]
    for a in range(SEEDS_PER_CLIP):
        if not pending:
            break
        paths = run_round(a, pending)
        embs = tools.embed(list(paths.values()))
        still = []
        for s in pending:
            p = paths[s]
            heard = tools.transcribe(lang, p) if os.path.isfile(p) else None
            r = evaluate(p, text, heard, embs.get(p), ref_emb)
            tries.setdefault(s, []).append(r)
            print(f"{lang} {voice} {clip_name(voice, *s)} try {a + 1}: basic {r['basic_reason'] or 'ok'}, cosine {r['cosine']}, wer {r['wer']}, passes {r['passes']}", flush=True)
            if r["passes"] != 3:
                still.append(s)
        pending = still

    # 3. the chosen try of every clip, and the logs of all
    chosen_rows, try_rows, missing = [], [], 0
    for s in grid():
        t = tries[s]
        i, mode = best_try(t)
        for k, r in enumerate(t):
            try_rows.append(log_row(lang, voice, s[0], s[1], len(t), k, seeds[(s[0], s[1], k)], "chosen" if k == i else "", r))
        chosen_rows.append(log_row(lang, voice, s[0], s[1], len(t), i, seeds[(s[0], s[1], i)], mode, t[i]))
        src = t[i]["path"]
        if src and os.path.isfile(src):
            os.replace(src, os.path.join(clips_dir, clip_name(voice, *s) + ".wav"))
        else:
            missing += 1
            print(f"{lang} {voice} {clip_name(voice, *s)}: no try made a clip", flush=True)
    for name, rows in ((f"clips-{lang}-{voice}.tsv", chosen_rows), (f"tries-{lang}-{voice}.tsv", try_rows)):
        with open(os.path.join(out, name), "w", encoding="utf-8") as f:
            f.write("\t".join(TSV_COLUMNS) + "\n")
            for row in rows:
                f.write("\t".join(row) + "\n")
    n_pass = sum(1 for r in chosen_rows if r[8] == "pass")
    print(f"{lang} {voice}: {len(chosen_rows)} clips, {n_pass} passed all checks, {len(chosen_rows) - n_pass} are best tries, {missing} missing", flush=True)
    return missing


# ---- the pack of a language

def index_json(lang, files):
    clips = []
    for v in VOICES:
        for e in STEPS:
            for x in STEPS:
                clips.append({"voice": v, "emotion": e, "expression": x, "file": clip_name(v, e, x) + ".wav"})
    assert sorted(c["file"] for c in clips) == sorted(files)
    return {
        "format": 1,
        "language": lang,
        "model": MODEL,
        "modelLicense": "Apache-2.0",
        "note": "Designed for Quillbinder; no real person's voice. Each clip was made from a written description, not from a recording.",
        "text": TEXTS[lang],
        "voices": {v: {"description": d} for v, d in VOICES.items()},
        "emotionAxis": "1 whiny, 3 neutral, 5 happy",
        "expressionAxis": "1 calm, 3 even, 5 active",
        "emotions": {str(k): v for k, v in EMOTIONS.items()},
        "expressions": {str(k): v for k, v in EXPRESSIONS.items()},
        "presets": {n: {"emotion": e, "expression": x} for n, (e, x) in PRESETS.items()},
        "clips": clips,
    }


def pack(lang, src, out):
    if lang not in TEXTS:
        sys.exit(f"no reference text for {lang}")
    found = {}
    for root, _dirs, names in os.walk(src):
        for n in names:
            if n.endswith(".wav") and re.fullmatch(r"[a-z0-9]+-e[1-5]x[1-5]\.wav", n):
                found.setdefault(n, os.path.join(root, n))
    want = [clip_name(v, e, x) + ".wav" for v in VOICES for e in STEPS for x in STEPS]
    lacking = [n for n in want if n not in found]
    if lacking:
        sys.exit(f"{lang}: {len(lacking)} clips are missing, for example {' '.join(lacking[:5])}")
    os.makedirs(out, exist_ok=True)
    zp = os.path.join(out, f"read-aloud-styles-{lang}.zip")
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
        for n in sorted(want):
            z.write(found[n], n)
        z.writestr("styles.json", json.dumps(index_json(lang, want), ensure_ascii=False, indent=1) + "\n")
    print(f"{zp}: {os.path.getsize(zp)} bytes, {len(want) + 1} files")
    return zp


# ---- the summary

def read_tsv(path):
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    head = lines[0].split("\t")
    return [dict(zip(head, ln.split("\t"))) for ln in lines[1:] if ln]


def summary(dirs, n=3):
    rows = []
    for d in dirs:
        for root, _dirs, names in os.walk(d):
            for name in sorted(names):
                if name.startswith("clips-") and name.endswith(".tsv"):
                    rows += read_tsv(os.path.join(root, name))
    if not rows:
        return "No clip logs found.\n"
    out = [f"## Style clips: {len(rows)} clips", ""]
    best = [r for r in rows if r["mode"] == "best-try"]
    out.append(f"{len(rows) - len(best)} passed all checks, {len(best)} use the best try of three (speaker check: cosine of at least {SPEAKER_MIN}; "
               f"understanding check: word error rate of at most {WER_MAX}).")
    cos = sorted(float(r["cosine"]) for r in rows if r["cosine"] and (r["emotion"], r["expression"]) != (str(MIDDLE[0]), str(MIDDLE[1])))
    wers = sorted(float(r["wer"]) for r in rows if r["wer"])
    for label, vals in (("cosine", cos), ("word error rate", wers)):
        if vals:
            q = lambda p: vals[min(len(vals) - 1, int(p * len(vals)))]
            out.append(f"- {label} of the chosen clips: min {vals[0]:.3f}, 10 % {q(0.10):.3f}, median {statistics.median(vals):.3f}, 90 % {q(0.90):.3f}, max {vals[-1]:.3f}")
    out += ["", "### Weakest clips per voice", "", "| language | voice | lowest cosine | highest word error rate |", "|---|---|---|---|"]
    keys = sorted({(r["language"], r["voice"]) for r in rows})
    for lang, voice in keys:
        mine = [r for r in rows if r["language"] == lang and r["voice"] == voice]
        low = sorted((r for r in mine if r["cosine"] and (r["emotion"], r["expression"]) != (str(MIDDLE[0]), str(MIDDLE[1]))), key=lambda r: float(r["cosine"]))[:n]
        high = sorted((r for r in mine if r["wer"]), key=lambda r: -float(r["wer"]))[:n]
        a = "; ".join(f"{r['file'].replace('.wav', '')} {float(r['cosine']):.3f}" for r in low) or "-"
        b = "; ".join(f"{r['file'].replace('.wav', '')} {float(r['wer']):.3f}" for r in high) or "-"
        out.append(f"| {lang} | {voice} | {a} | {b} |")
    return "\n".join(out) + "\n"


def main():
    a = sys.argv
    if len(a) >= 3 and a[1] == "check":
        bad = 0
        for p in a[2:]:
            why = DV.clip_problem(p)
            print(f"{p}: {'OK' if why is None else why}")
            bad += why is not None
        sys.exit(1 if bad else 0)
    if len(a) == 11 and a[1] == "make":
        lang, voice = a[2], a[3]
        if lang not in TEXTS or voice not in VOICES:
            sys.exit(f"unknown language or voice: {lang} {voice}")
        os.makedirs(a[10], exist_ok=True)
        missing = make(lang, voice, Tools(a[4], a[5], a[6], a[7], a[8], a[9]), a[10])
        sys.exit(1 if missing else 0)
    if len(a) == 5 and a[1] == "pack":
        pack(a[2], a[3], a[4])
        return
    if len(a) >= 3 and a[1] == "summary":
        sys.stdout.write(summary(a[2:]))
        return
    sys.exit(__doc__)


if __name__ == "__main__":
    main()
