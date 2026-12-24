#!/usr/bin/env python3
"""Suite packpins (Android 0.109.1, items 206, 207, 215 and 220): the ready-made packs the APK is built from are pinned to
their current recipes.

packaging/android/android-deps-pack.sh takes a pack (ggml, whisper.cpp, qwentts.cpp and Sonic; the crypto libraries; Hunspell;
OpenSSL; FFmpeg) only when a line of QB_ANDROID_PACKS names the hash of its recipe (the build script, the pins of Linux's recipe
it reads, and the NDK's version); else the build makes the library from its source. Until Android 0.109.1 the AI engine's pin
named the recipe of 2026-12-05, before AI Engine 1.3 (the processor threads from QWENTTS_N_THREADS, Vulkan): it never matched,
and every build made the engine anew. This check computes each recipe of the APK's ABI (arm64-v8a) with the NDK version the
workflows name, and asks android.yml and android-system-test.yml for a pin of exactly that recipe.

  python3 -I tests/pack_pins_tests.py
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


ci = read(".github/workflows/android.yml")
st = read(".github/workflows/android-system-test.yml")
ndk = (re.search(r"^\s*QB_NDK:\s*([0-9.]+)\s*$", ci, re.M) or [None, ""])[1]
check("android.yml names the NDK's version", bool(ndk), ndk)
check("android-system-test.yml names the same NDK", re.search(r"^\s*QB_NDK:\s*%s\s*$" % re.escape(ndk), st, re.M) is not None)


def pins(text):
    """{name: (recipe hash, file, SHA-256)} of QB_ANDROID_PACKS."""
    out = {}
    for m in re.finditer(r"^\s+([a-z0-9]+-(?:arm64-v8a|x86_64)) ([0-9a-f]{64}) (\S+\.tar\.xz) ([0-9a-f]{64})\s*$", text, re.M):
        out[m.group(1)] = (m.group(2), m.group(3), m.group(4))
    return out


fake = tempfile.mkdtemp(prefix="qb-ndk-")
with open(os.path.join(fake, "source.properties"), "w") as fh:
    fh.write("Pkg.Desc = Android NDK\nPkg.Revision = %s\n" % ndk)
script = os.path.join(ROOT, "packaging", "android", "android-deps-pack.sh")
for name in ("aiengine-arm64-v8a", "crypto-arm64-v8a", "hunspell-arm64-v8a", "openssl-arm64-v8a", "ffmpeg-arm64-v8a"):
    r = subprocess.run(["bash", script, "hash", name, fake], capture_output=True, text=True)
    recipe = r.stdout.strip()
    check(f"{name}: its recipe can be computed", r.returncode == 0 and re.fullmatch(r"[0-9a-f]{64}", recipe) is not None, r.stderr)
    have = pins(ci).get(name)
    check(f"{name}: android.yml pins the pack of its current recipe ({recipe[:16]})", have is not None and have[0] == recipe,
          have[0][:16] if have else "no pin")
    if have:
        check(f"{name}: the pinned file is named by its recipe", have[1] == f"{name}-android-{recipe[:16]}.tar.xz", have[1])
    other = pins(st).get(name)
    check(f"{name}: android-system-test.yml pins the same", other is None or other == have, other)

ai = read("packaging/android/android-ai-engine.sh")
check("the AI engine's recipe has AI Engine 1.3's change (the threads from QWENTTS_N_THREADS)", 'getenv("QWENTTS_N_THREADS")' in ai
      and "threads-env" in ai)
check("the AI engine package is version 1.4", '"version": "1.4"' in read("addons/ai-engine/manifest.json"))

# (Android 0.110.0, S-F14 on the emulated tablet) Android's loader does not look beside a library for what it needs: the program loads
# the engine's parts first, by name. A part of the package that is not on that list (libllama.so was not) leaves the whole AI engine
# unloaded, and with it Read Aloud, Speech Transcription and the Translation Helper.
packed = re.search(r"^\s*for l in ((?:lib[\w.-]+\.so ?)+); do cp -L \"\$E/lib/\$l\"", read("packaging/android/android-engines.sh"), re.M)
first = re.search(r"preloadEngineParts\(path, \{(.*?)\}\);", read("src/core/AiEngine.cpp"), re.S)
packed = packed[1].split() if packed else []
first = re.findall(r'QStringLiteral\("([^"]+)"\)', first[1]) if first else []
check("every library that the AI engine's package holds beside libqbai is loaded before it", len(packed) >= 6 and sorted(packed) == sorted(first),
      f"package: {' '.join(packed)}; loaded first: {' '.join(first)}")
check("... ggml's two before the others, which need them", first[:2] == ["libggml-base.so", "libggml.so"], " ".join(first))

print(f"\n{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
