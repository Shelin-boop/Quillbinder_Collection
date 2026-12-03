#!/usr/bin/env python3
"""The catalog of the release models-5 (format 1, src/core/AiCatalog.h) from tools/models/models-5.json.

  make-catalog.py build <built dir> <texts dir> <out dir> [--defs models-5.json] [--sources models-5-sources.json]
      the job "catalog": copies every file of every model into <out dir> under its asset name (a built file from
      <built dir>/<from>, a license text from <texts dir>; --without-pocket lists the Pocket TTS models unpublished), measures size and SHA-256, checks the pins of copied
      third-party files, writes <out dir>/catalog.json. A shared asset is written once. Any missing file stops it.
  make-catalog.py models-json <resources/ai/models.json> [--catalog catalog.json]
      writes the program's built-in catalog: the same entries; sizes and SHA-256 from the catalog.json of a run, else
      only from the pins (a file without a checksum makes its model "not published yet" in the program). The voice packs
      (kind "voicepack", files marked "external": made by the job "voices", not by "build") get "size": 0 and
      "sha256": "" until a catalog.json of a voices run measured them: the placeholders the program's checks refuse.
  make-catalog.py styles <zip dir> <new catalog.json> [--defs6 models-6.json]
      the catalog of the release models-6 (the style packs of Read Aloud, 0.100.0): the seven entries of models-6.json with the size
      and SHA-256 of read-aloud-styles-<lang>.zip measured; all seven zips must be in <zip dir>.
  make-catalog.py styles-json <resources/ai/models.json> --catalog <catalog.json of models-6>
      fills the size and SHA-256 of the packs into the entries styles-<lang> of the program's catalog (they are added, with the
      placeholders 0 and "" that make a pack "not published yet", when the file has none; every other entry stays as it is).
      Without --catalog only the placeholder entries are added.
  make-catalog.py kokoro <dir> <new catalog.json> [--defs7 models-7.json] [--sources7 models-7-sources.json]
      the catalog of the release models-7 (Kokoro for Read Aloud, 0.100.0): the entries of models-7.json with the size and SHA-256 of
      every file in <dir> measured (the English files must equal their pins); an entry with a file that was not made is listed
      unpublished (no checksums), so a failed German export still leaves a catalog.
  make-catalog.py kokoro-json <resources/ai/models.json> --catalog <catalog.json of models-7>
      fills the sizes and SHA-256 into the Kokoro entries of the program's catalog (added with placeholders 0 and "" when the file has none).
  make-catalog.py voices <catalog.json of the release> <zip dir> <new catalog.json>
      the job "voices": adds (or replaces) the entries of the voice packs of the models whose zip files are in <zip dir>
      (read-aloud-voices-<lang>.zip) with size and SHA-256 measured; every other entry stays as it is.

Texts (in <texts dir>): apache-2.0.txt, cc-by-4.0.txt, cc-by-sa-4.0.txt, cc0-1.0.txt. The text "pocket-voices" is made
here from tools/models/pocket-voices.json; "a+b" joins two texts.
"""
import argparse
import hashlib
import json
import math
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DROP_FILE_KEYS = ("from", "text", "pin")


def load(path):
    with open(path, encoding="utf-8") as fh:
        return json.load(fh)


def sha256_of(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def voices_text():
    doc = load(os.path.join(HERE, "pocket-voices.json"))
    lines = ["Preset voices of Pocket TTS in this model",
             "=========================================", "",
             "The model is Kyutai's Pocket TTS (Creative Commons Attribution 4.0). Each preset voice was made by Kyutai from the",
             "recording named below; the license is the one Kyutai's voice repository (huggingface.co/kyutai/tts-voices) states",
             "for that recording. CC-BY-4.0: attribution is required (the datasets: VCTK, Alba MacKenna's recordings); CC0-1.0:",
             "no conditions (Voice-Zero, Kyutai's voice donations and own recordings).", ""]
    for name, v in sorted(doc["voices"].items()):
        lines.append(f"{name:16s} {v['license']:10s} {v['source']}")
    lines += ["", "Voices of the original model that are not included: those without a license statement for their recording, and",
              "those whose recording is non-commercial. Do not use a voice to imitate a person without their consent."]
    return "\n".join(lines) + "\n"


def text_for(key, texts_dir):
    if key == "pocket-voices":
        return voices_text().encode("utf-8")
    parts = []
    for k in key.split("+"):
        with open(os.path.join(texts_dir, k + ".txt"), "rb") as fh:
            parts.append(fh.read())
    return (b"\n\n" + b"=" * 78 + b"\n\n").join(parts)


def pin_for(sources, pin):
    group, path = pin
    for f in sources["groups"][group]["files"]:
        if f["path"] == path:
            return f
    sys.exit(f"no pin for {group}/{path}")


def entry(model, files):
    out = {k: v for k, v in model.items() if k != "files"}
    out["files"] = files
    total = sum(f.get("size", 0) for f in files)
    if all("size" in f for f in files):
        out["sizeMB"] = max(1, math.ceil(total / (1024 * 1024)))
    return out


def build(args):
    defs, sources = load(args.defs), load(args.sources)
    os.makedirs(args.out, exist_ok=True)
    seen = {}
    models = []
    for m in defs["models"]:
        files = []
        if "voicepack" in m.get("kinds", []):
            continue   # made by the job "voices" (the subcommand voices), after the release exists
        if args.without_pocket and m["engine"] == "pocket-tts":
            # not made in this run: listed without size and SHA-256, which the program shows as "not published yet"
            models.append(entry(m, [{"name": f["name"], "asset": f["asset"]} for f in m["files"]]))
            continue
        for f in m["files"]:
            asset = f["asset"]
            dest = os.path.join(args.out, asset)
            if asset not in seen:
                if "from" in f:
                    src = os.path.join(args.built, f["from"])
                    if not os.path.isfile(src):
                        sys.exit(f"{m['id']}: the built file {f['from']} is missing")
                    shutil.copyfile(src, dest)
                elif "text" in f:
                    with open(dest, "wb") as fh:
                        fh.write(text_for(f["text"], args.texts))
                else:
                    sys.exit(f"{m['id']}: {f['name']} has neither 'from' nor 'text'")
                size, digest = os.path.getsize(dest), sha256_of(dest)
                if "pin" in f:
                    p = pin_for(sources, f["pin"])
                    if p["size"] != size or p.get("sha256") != digest:
                        sys.exit(f"{asset}: size or SHA-256 differs from the pin of {f['pin']}")
                if size <= 0:
                    sys.exit(f"{asset} is empty")
                if size >= 2 * 1024 ** 3:
                    sys.exit(f"{asset} is {size} bytes: a release asset may have less than 2 GiB")
                seen[asset] = (size, digest)
            size, digest = seen[asset]
            files.append({"name": f["name"], "asset": asset, "size": size, "sha256": digest})
        models.append(entry(m, files))
    catalog = {"format": 1, "release": defs["release"], "models": models}
    with open(os.path.join(args.out, "catalog.json"), "w", encoding="utf-8") as fh:
        json.dump(catalog, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{len(models)} models, {len(seen)} files, {sum(s for s, _ in seen.values()):,} bytes")


def models_json(args):
    defs, sources = load(args.defs), load(args.sources)
    kept = []   # the entries of other releases (the style packs of models-6, Kokoro of models-7: they name their "release") and the speech model at its own address stay: this mode writes the entries of models-5
    offered = set()   # 0.100.0: the models of models-5 the program still offers (Pocket TTS and two Qwen3-TTS sizes left it)
    if os.path.isfile(args.target):
        old = load(args.target).get("models", [])
        other = lambda m: bool(m.get("release")) or bool({"stylepack", "asr"} & set(m.get("kinds", [])))
        kept = [m for m in old if other(m)]
        offered = {m["id"] for m in old if not other(m)}
    measured = {}
    if args.catalog:
        for m in load(args.catalog)["models"]:
            for f in m["files"]:
                measured[f["asset"]] = f
    models = []
    for m in defs["models"]:
        if offered and m["id"] not in offered:
            continue
        files = []
        for f in m["files"]:
            item = {"name": f["name"], "asset": f["asset"]}
            if f["asset"] in measured:
                item["size"], item["sha256"] = measured[f["asset"]]["size"], measured[f["asset"]]["sha256"]
            elif "pin" in f:
                p = pin_for(sources, f["pin"])
                item["size"], item["sha256"] = p["size"], p["sha256"]
            elif f.get("external"):
                item["size"], item["sha256"] = 0, ""   # a placeholder: filled from the catalog.json of the voices run
            files.append(item)
        models.append(entry(m, files))
    models += kept
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump({"format": 1, "release": defs["release"], "models": models}, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {len(models)} models")


def voices(args):
    defs = load(args.defs)
    cat = load(args.catalog)
    have = {m["id"]: i for i, m in enumerate(cat["models"])}
    added = 0
    for m in defs["models"]:
        if "voicepack" not in m.get("kinds", []):
            continue
        files = []
        for f in m["files"]:
            path = os.path.join(args.zips, f["asset"])
            if not os.path.isfile(path):
                continue
            size = os.path.getsize(path)
            if size <= 0 or size >= 2 * 1024 ** 3:
                sys.exit(f"{path}: {size} bytes")
            files.append({"name": f["name"], "asset": f["asset"], "size": size, "sha256": sha256_of(path)})
        if len(files) != len(m["files"]):
            continue   # this language was not made in this run
        e = entry(m, files)
        if m["id"] in have:
            cat["models"][have[m["id"]]] = e
        else:
            cat["models"].append(e)
        added += 1
    if added == 0:
        sys.exit("no voice pack zip found")
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump(cat, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {added} voice packs added, {len(cat['models'])} models")


def styles_entries(defs6, measured):
    """The style pack entries of models-6.json; a pack in <measured> ({asset: {size, sha256}}) gets its numbers, else the placeholders."""
    out = []
    for m in defs6["models"]:
        files = []
        for f in m["files"]:
            item = {"name": f["name"], "asset": f["asset"]}
            item["size"], item["sha256"] = (measured[f["asset"]]["size"], measured[f["asset"]]["sha256"]) if f["asset"] in measured else (0, "")
            files.append(item)
        out.append(entry(m, files))
    return out


def styles(args):
    defs6 = load(args.defs6)
    measured = {}
    for m in defs6["models"]:
        for f in m["files"]:
            path = os.path.join(args.zips, f["asset"])
            if not os.path.isfile(path):
                sys.exit(f"{path} is missing")
            size = os.path.getsize(path)
            if size <= 0 or size >= 2 * 1024 ** 3:
                sys.exit(f"{path}: {size} bytes")
            measured[f["asset"]] = {"size": size, "sha256": sha256_of(path)}
    cat = {"format": 1, "release": defs6["release"], "models": styles_entries(defs6, measured)}
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump(cat, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {len(cat['models'])} style packs, {sum(v['size'] for v in measured.values()):,} bytes")


def styles_json(args):
    defs6 = load(args.defs6)
    measured = {}
    if args.catalog:
        cat = load(args.catalog)
        if cat.get("release") != defs6["release"]:
            sys.exit(f"{args.catalog} is the catalog of {cat.get('release')}, not of {defs6['release']}")
        for m in cat["models"]:
            for f in m["files"]:
                if f.get("size", 0) > 0 and len(f.get("sha256", "")) == 64:
                    measured[f["asset"]] = f
    doc = load(args.target)
    have = {m["id"]: i for i, m in enumerate(doc["models"])}
    for e in styles_entries(defs6, measured):
        if e["id"] in have:
            doc["models"][have[e["id"]]] = e
        else:
            doc["models"].append(e)
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump(doc, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {len(measured)} style packs with their size and SHA-256, {len(defs6['models']) - len(measured)} not published yet")


def kokoro_entries(defs7, sources, measured):
    """The entries of models-7.json; a file in <measured> ({asset: {size, sha256}}) gets its numbers, else its pin, else the placeholders."""
    out = []
    for m in defs7["models"]:
        files = []
        for f in m["files"]:
            item = {"name": f["name"], "asset": f["asset"]}
            if f["asset"] in measured:
                item["size"], item["sha256"] = measured[f["asset"]]["size"], measured[f["asset"]]["sha256"]
            else:
                item["size"], item["sha256"] = 0, ""
            files.append(item)
        e = entry(m, files)
        if not any(f["size"] for f in files):
            e["sizeMB"] = m["sizeMB"]   # no measurement yet: the estimate of the definition
        out.append(e)
    return out


def kokoro(args):
    """The catalog of the release models-7: every file in <dir> is measured; the pinned English files must match their pins; the German
    files may be missing (then the German entries are listed unpublished: the workflow says so and the lead waits for a new release)."""
    defs7, sources = load(args.defs7), load(args.sources7)
    measured = {}
    for m in defs7["models"]:
        for f in m["files"]:
            path = os.path.join(args.dir, f["asset"])
            if not os.path.isfile(path):
                if "external" in f:
                    continue   # a German file that was not made
                sys.exit(f"{path} is missing")
            size = os.path.getsize(path)
            if size <= 0 or size >= 2 * 1024 ** 3:
                sys.exit(f"{path}: {size} bytes")
            digest = sha256_of(path)
            if "pin" in f:
                p = pin_for(sources, f["pin"])
                if p["size"] != size or p["sha256"] != digest:
                    sys.exit(f"{path}: size or SHA-256 differs from the pin of {f['pin']}")
            measured[f["asset"]] = {"size": size, "sha256": digest}
    models = []
    for e in kokoro_entries(defs7, sources, measured):
        # a model with a missing file is listed without any checksum ("not published yet" in the program)
        if any(not (f.get("size") and f.get("sha256")) for f in e["files"]):
            e["files"] = [{"name": f["name"], "asset": f["asset"]} for f in e["files"]]
            print(f"{e['id']}: not made in this run, listed as not published")
        models.append(e)
    cat = {"format": 1, "release": defs7["release"], "models": models}
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump(cat, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {len(models)} models, {len(measured)} files measured")


def kokoro_json(args):
    defs7, sources = load(args.defs7), load(args.sources7)
    measured = {}
    if args.catalog:
        cat = load(args.catalog)
        if cat.get("release") != defs7["release"]:
            sys.exit(f"{args.catalog} is the catalog of {cat.get('release')}, not of {defs7['release']}")
        for m in cat["models"]:
            for f in m["files"]:
                if f.get("size", 0) > 0 and len(f.get("sha256", "")) == 64:
                    measured[f["asset"]] = f
    doc = load(args.target)
    have = {m["id"]: i for i, m in enumerate(doc["models"])}
    for e in kokoro_entries(defs7, sources, measured):
        if e["id"] in have:
            doc["models"][have[e["id"]]] = e
        else:
            doc["models"].append(e)
    with open(args.target, "w", encoding="utf-8") as fh:
        json.dump(doc, fh, ensure_ascii=False, indent=1)
        fh.write("\n")
    print(f"{args.target}: {len(measured)} Kokoro files with their size and SHA-256")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--defs", default=os.path.join(HERE, "models-5.json"))
    ap.add_argument("--sources", default=os.path.join(HERE, "models-5-sources.json"))
    ap.add_argument("--defs6", default=os.path.join(HERE, "models-6.json"))
    ap.add_argument("--defs7", default=os.path.join(HERE, "models-7.json"))
    ap.add_argument("--sources7", default=os.path.join(HERE, "models-7-sources.json"))
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("built")
    b.add_argument("texts")
    b.add_argument("out")
    b.add_argument("--without-pocket", action="store_true", help="Pocket TTS was not made: its models are listed unpublished")
    j = sub.add_parser("models-json")
    j.add_argument("target")
    j.add_argument("--catalog")
    v = sub.add_parser("voices")
    v.add_argument("catalog")
    v.add_argument("zips")
    v.add_argument("target")
    st = sub.add_parser("styles")
    st.add_argument("zips")
    st.add_argument("target")
    sj = sub.add_parser("styles-json")
    sj.add_argument("target")
    sj.add_argument("--catalog")
    ko = sub.add_parser("kokoro")
    ko.add_argument("dir")
    ko.add_argument("target")
    kj = sub.add_parser("kokoro-json")
    kj.add_argument("target")
    kj.add_argument("--catalog")
    args = ap.parse_args()
    {"build": build, "models-json": models_json, "voices": voices, "styles": styles, "styles-json": styles_json,
     "kokoro": kokoro, "kokoro-json": kokoro_json}[args.cmd](args)


if __name__ == "__main__":
    main()
