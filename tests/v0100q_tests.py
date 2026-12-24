#!/usr/bin/env python3
"""Suite v0100q (0.100.0): the audit's findings of the Translation Helper 2.0 that a Python check can hold: the message sets of
the add-on's translation files (TRANSLATION-12), the texts of the manifest (TRANSLATION-8, 13) and the engine's source (TRANSLATION-7,
11, 14: the engine needs CTranslate2 and a model, so these are checks of the source; the behavior is checked by the add-on's own
programs, addons/translation-proofreading/source/tests).

  python3 -I tests/v0100q_tests.py
"""
import json
import os
import re
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "addons", "translation-proofreading", "source")
FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


def read(p):
    with open(p, encoding="utf-8") as fh:
        return fh.read()


def messages(path):
    out = {}
    for c in ET.parse(path).getroot().findall("context"):
        name = c.find("name").text
        for m in c.findall("message"):
            com = m.find("comment")
            out[(name, m.find("source").text, com.text if com is not None else None)] = m
    return out


# ---- TRANSLATION-12: every language file has every source text (finished or as an unfinished entry)
tdir = os.path.join(SRC, "translations")
de = messages(os.path.join(tdir, "tp_de.ts"))
check("tp_de.ts has every entry finished",
      all(m.find("translation").get("type") is None for m in de.values()), "an unfinished German entry")
langs = sorted(f[3:5] for f in os.listdir(tdir) if re.fullmatch(r"tp_..\.ts", f))
check("the add-on has the German translation file only (0.108.0: English and German)", langs == ["de"], langs)
for lang in langs:
    have = messages(os.path.join(tdir, f"tp_{lang}.ts"))
    check(f"tp_{lang}.ts has the same texts as tp_de.ts", set(have) == set(de),
          f"missing {len(set(de) - set(have))}, extra {len(set(have) - set(de))}")
    bad = [k for k, m in have.items() if m.find("translation").get("type") is None and not
           ("".join(m.find("translation").itertext()).strip() or m.get("numerus") == "yes")]
    check(f"tp_{lang}.ts: an empty entry is marked unfinished", not bad, bad[:2])

# 0.110.0: the contexts the sources ask for are those of the file (the texts of Work.cpp were asked for under another name and stayed
# in English in a German program)
asked = set()
for name in sorted(os.listdir(os.path.join(SRC, "src"))):
    if name.endswith((".cpp", ".h")):
        asked |= set(re.findall(r'translate\("(tp[A-Za-z:]*)"', read(os.path.join(SRC, "src", name))))
known = {k[0] for k in de}
check("every context named in the add-on's sources is in the translation file", asked and asked <= known, sorted(asked - known))

# ---- TRANSLATION-8, 13: what the manifest says
a = json.loads(read(os.path.join(ROOT, "addons", "translation-proofreading", "manifest.json")))
b = json.loads(read(os.path.join(SRC, "packaging", "manifest.json")))
check("both manifests say the same", a == b)
news = " ".join(a["whatsNew"])
check("no claim that a loading model can be stopped", "can be stopped too" not in news and "loading can be stopped" not in news)
check("the news name the language start values", "Automatic" in news and "not carried over" in news)

# ---- the engine's source
eng = read(os.path.join(SRC, "src", "engine", "Engine.cpp"))
check("TRANSLATION-7: the writer's text is encoded as plain text", "encodePlain(text)" in eng and "userPart" not in eng)
check("TRANSLATION-7: no template text built with the writer's text",
      not re.search(r"bpe\.encode\([^)]*(sourceText|before)\)", eng))
check("TRANSLATION-11: a stopped batch comes back empty", "o.cancel->load())\n            return QStringList(int(texts.size())" in eng)
check("TRANSLATION-14: the kept prompts are bounded and a one-off prompt is not kept",
      "cachedPrompts.size() >= 2" in eng and "o.cacheSystem" in eng)
work = read(os.path.join(SRC, "src", "Work.cpp"))
check("TRANSLATION-14: single words and other words do not keep their prompt", work.count("cacheSystem = false") >= 3)

print(f"{FAILS} failure(s)")
raise SystemExit(1 if FAILS else 0)
