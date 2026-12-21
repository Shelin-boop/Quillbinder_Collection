"""Render a private bilingual draft from win-release.sh output. No signing or upload."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import sys

ROOT = Path(__file__).resolve().parents[1]


def draft(stage, feed_path, tag, repo="Shelin-boop/Quillbinder_Collection"):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", tag):
        raise ValueError("Expected one versioned GitHub tag")
    tools = runpy.run_path(str(ROOT / "tools/update-feed.py"))
    var = tools["cmake_var"]
    version = var("APP_VERSION_WINDOWS")
    label = var("APP_VERSION_LABEL_WINDOWS")
    suffix = "-" + label if label else ""
    name = f"Quillbinder-{version}-full{suffix}-windows-x64-setup.exe"
    setup = stage / "files" / name
    if (setup.is_symlink() or not setup.is_file() or not setup.stat().st_size
            or list(setup.parent.iterdir()) != [setup]):
        raise ValueError("Expected the single full setup from win-release.sh")
    with setup.open("rb") as stream:
        digest = hashlib.sha256()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    checksum = (stage / "full-setup.sha256").read_text(encoding="ascii").rstrip("\n")
    if checksum not in (digest.hexdigest() + "  " + name, digest.hexdigest() + " *" + name):
        raise ValueError("Installer and full-setup.sha256 disagree")
    base = f"https://github.com/{repo}/releases/download/{tag}/"
    size = setup.stat().st_size
    feed = json.loads(feed_path.read_bytes())
    # Windows 0.109.1: the collection's feed, the other systems' blocks as published
    if feed["format"] != 1 or "windows-x64" not in feed["systems"]:
        raise ValueError("Expected a format 1 feed with a Windows block")
    program = feed["systems"]["windows-x64"]["program"]
    if (program["version"] != version or program["label"] != label
            or program["runtime"] != tools["windows_runtime"]()
            or {"update", "setup", "appimage", "appimageFull", "apk"} & program.keys()
            or program["setupFull"] != dict(name=name, url=base + name, size=size,
                                             sha256=digest.hexdigest())):
        raise ValueError("Feed does not match Windows build, tag or installer")
    body = (ROOT / "docs/release-notes-template.md").read_text(encoding="utf-8")
    replacements = {"VERSION": version + suffix, "FULL_INSTALLER_URL": base + name,
                    "INSTALLER_SIZE": f"{size / 1048576:.2f} MiB",
                    "CHECKSUM_URL": base + "full-setup.sha256"}
    for token, value in replacements.items():
        if body.count(token) != (2 if token in ("FULL_INSTALLER_URL", "INSTALLER_SIZE") else 1):
            raise ValueError("Unexpected template placeholder count for " + token)
    return re.sub("|".join(replacements), lambda m: replacements[m.group()], body)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("feed", type=Path)
    parser.add_argument("tag")
    parser.add_argument("--repo", default="Shelin-boop/Quillbinder_Collection")
    args = parser.parse_args()
    try:
        sys.stdout.buffer.write(draft(args.stage, args.feed, args.tag, args.repo).encode("utf-8"))
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(str(error))
