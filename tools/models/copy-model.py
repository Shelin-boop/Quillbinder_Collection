#!/usr/bin/env python3
"""Make the files of the release models-8 (the project's own copy of the model Hy-MT3 7B small) from the downloaded ones.

  python3 -I tools/models/copy-model.py <sources.json> <license-head.txt> <srcdir> <outdir> [part size]

<srcdir> holds the files of both groups of <sources.json> (tools/models/fetch-hf.py). Writes to <outdir>: the model, unchanged, in parts
of 1,900,000,000 bytes (a file of a release may have less than 2 GiB; the Translation Helper joins them), the license file with
the note of who made and changed the model before it, and catalog.json with every file's size and SHA-256, as the Translation
Helper's catalog has them (addons/translation-proofreading/source/resources/catalog.json).
"""
import hashlib
import json
import os
import sys

MODEL = "hy-mt3-7b-small"


def main():
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    sources, head, src, out = sys.argv[1:5]
    part_size = int(sys.argv[5]) if len(sys.argv) == 6 else 1_900_000_000
    with open(sources, encoding="utf-8") as fh:
        pins = json.load(fh)
    model = pins["groups"][MODEL]["files"][0]
    license_pin = pins["groups"]["license"]["files"][0]
    os.makedirs(out, exist_ok=True)

    with open(os.path.join(src, license_pin["path"]), "rb") as fh:
        license_text = fh.read()
    if hashlib.sha256(license_text).hexdigest() != license_pin["sha256"]:
        sys.exit("the license file differs from its pin")
    with open(head, "rb") as fh:
        license_text = fh.read() + license_text
    asset = f"{MODEL}--MODEL-LICENSE.txt"
    with open(os.path.join(out, asset), "wb") as fh:
        fh.write(license_text)
    files = [{"name": "MODEL-LICENSE.txt", "asset": asset, "size": len(license_text),
              "sha256": hashlib.sha256(license_text).hexdigest()}]

    whole, size, parts = hashlib.sha256(), 0, []
    with open(os.path.join(src, model["path"]), "rb") as fh:
        while True:
            asset = f"{MODEL}--{model['path']}.part{len(parts) + 1}"
            h, n = hashlib.sha256(), 0
            with open(os.path.join(out, asset), "wb") as part:
                while n < part_size:
                    chunk = fh.read(min(1 << 20, part_size - n))
                    if not chunk:
                        break
                    part.write(chunk)
                    h.update(chunk)
                    whole.update(chunk)
                    n += len(chunk)
            if n == 0:
                os.remove(os.path.join(out, asset))
                break
            size += n
            parts.append({"asset": asset, "size": n, "sha256": h.hexdigest()})
    if size != model["size"] or whole.hexdigest() != model["sha256"]:
        sys.exit("the model differs from its pin")
    files.append({"name": model["path"], "asset": "", "size": size, "sha256": model["sha256"], "parts": parts})

    catalog = {"format": 2, "release": pins["release"], "models": [{"id": MODEL, "release": pins["release"], "files": files}]}
    with open(os.path.join(out, "catalog.json"), "w", encoding="utf-8") as fh:
        json.dump(catalog, fh, indent=1, ensure_ascii=False)
        fh.write("\n")
    print(f"{MODEL}: {size} bytes in {len(parts)} parts, all pins hold")


if __name__ == "__main__":
    main()
