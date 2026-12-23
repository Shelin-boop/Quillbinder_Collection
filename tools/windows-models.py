"""Verify the translator's pinned files against the public release metadata."""
import argparse
import json
from pathlib import Path
import re
import urllib.request

CATALOG = Path("addons/translation-proofreading/source/resources/catalog.json")


def size_at(url):
    """The size of a file at its maker's page (nothing is downloaded)."""
    with urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=60) as answer:
        return int(answer.headers.get("X-Linked-Size") or answer.headers.get("Content-Length") or -1)


def verify(catalog, releases, size_at=size_at):
    checked = 0
    for model in catalog["models"]:
        tag = model.get("release") or catalog["release"]
        # (Windows 0.110.0) a file with an address of its own (Hy-MT3 7B, from its maker) is on no release of ours
        assets = releases.get(tag, {}) if all(f.get("url") for f in model["files"]) else releases[tag]
        if not model["files"]:
            raise ValueError(f"{tag}: empty model")
        for file in model["files"]:
            parts = file.get("parts", [file])
            if not re.fullmatch("[0-9a-f]{64}", file["sha256"]):
                raise ValueError(f"{tag}: invalid file digest")
            if not parts or sum(p["size"] for p in parts) != file["size"]:
                raise ValueError(f"{tag}: inconsistent split size")
            if file.get("url"):
                if not re.match("https://huggingface.co/[^/]+/[^/]+/resolve/[0-9a-f]{40}/", file["url"]):
                    raise ValueError(f"{model['id']}: the address names no fixed version")
                if size_at(file["url"]) != file["size"]:
                    raise ValueError(f"{model['id']}: {file['name']} is not at its address")
                checked += 1
                continue
            for part in parts:
                name = part["asset"]
                if not re.fullmatch("[0-9a-f]{64}", part["sha256"]) or part["size"] <= 0:
                    raise ValueError(f"{tag}: invalid asset pin")
                if assets.get(name) != (part["size"], "sha256:" + part["sha256"]):
                    raise ValueError(f"{tag}: missing or mismatched asset {name}")
                checked += 1
    if not checked:
        raise ValueError("No model assets verified")
    return checked


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("metadata", type=Path)
    folder = parser.parse_args().metadata
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    releases = {}
    for path in folder.glob("models-*.json"):
        entries = json.loads(path.read_text(encoding="utf-8"))
        assets = {x["name"]: (x["size"], x["digest"]) for x in entries}
        if len(assets) != len(entries):
            raise ValueError(f"{path.stem}: duplicate assets")
        releases[path.stem] = assets
    print(f"Verified {verify(catalog, releases)} catalog asset references against release sizes and SHA-256 digests")
