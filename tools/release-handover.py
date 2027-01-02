#!/usr/bin/env python3
"""Writes RELEASE_HANDOVER.md: the released Linux program, and only what changed since the release before it.

    tools/release-handover.py --tag <tag> --commit <source commit> --kind tested|untested
        [--results <runner output or run log>]... [--start-test passed|failed] [--out RELEASE_HANDOVER.md]
        [--used-entries <file>] [--repo owner/name] [--root <repository>]
        [--releases-json <file>] [--issues-json <file>]

Python's standard library, git and gh only. The layout is fixed: a header, then the sections 1 to 8 with the same
headings every time (HEADINGS below).

- The previous release: the newest release on the Releases page published before this one, with a Linux AppImage
  among its files and another source commit (so a tested release of an untested release's files, same commit, uses
  the same range again). Without one, the range starts at the empty tree.
- Sections 1, 2 and 7 come from the entry files in handover/ (format: handover/README.md) that were added or changed
  in the range, read at the source commit. --used-entries writes their paths, one per line. Section 1 lists the kinds
  added, changed, fixed and removed; section 7 the kind defect, a defect the version still has (its state is
  unfinished). An entry of the kind defect with the state finished counts as fixed: the entries of this line up to
  Android 0.110.0 were written so (the Linux line refuses them since 2026-12-22).
- An entry is "verified" when it names suites and every one of them passed in this release's own run (--results:
  tools/run-all-tests.sh's output, or the log of the run that ran it; a later line of a suite counts over an earlier
  one, as the run of the failed suites once more); "unfinished" when it is marked so; otherwise "untested".
- Section 3 reads the versions from the files that pin them (tools/security-watch.json names the file and pattern
  of each part) and from every Cargo.lock, at both commits.
- Section 4 maps suites to their files by tools/run-all-tests.sh (up to Android 0.108) or packaging/android/android-tests.sh
  (since Android 0.109.0) and tests/CMakeLists.txt, at both commits.
- Files that only the Windows or Android programs use are left out everywhere (other_system()).
- --releases-json and --issues-json replace gh (a list of releases as the REST API gives them, each optionally with
  "commit"; a list of {"number", "title"}), for runs without a network.
"""
import argparse
import datetime
import fnmatch
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import file_names  # noqa: E402 (beside this file: what a file of a release is, by its name)

HEADINGS = [
    "## 1 Functionality",
    "## 2 UI, behavior, file formats, interfaces, protocols",
    "## 3 Dependencies",
    "## 4 Test cases",
    "## 5 Test results",
    "## 6 Coverage gaps",
    "## 7 Known defects",
    "## 8 Changes without description",
]
KINDS = ("added", "changed", "fixed", "removed", "defect")
AREAS = ("ui", "behavior", "file-format", "interface", "protocol", "other")
AREA_TITLES = [("ui", "UI"), ("behavior", "Behavior"), ("file-format", "File formats"), ("interface", "Interfaces"),
               ("protocol", "Protocols")]
STATES = ("finished", "unfinished")
ENTRY_DIR = "handover/"
EMPTY_TREE = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"
TAG_RE = re.compile(r"^v\d+\.\d+\.\d+(?:-[A-Za-z0-9.-]+)?$")
# the files the released program is built from or carries (the documents: those resources/resources.qrc puts in)
PROGRAM = ("CMakeLists.txt", "cmake/", "src/", "plugins/", "addons/", "engines/", "resources/", "translations/",
           "packaging/", "docs/manual.md", "docs/quick-start.md", "docs/developer-guide.md", "docs/mindmap-help.md", "docs/nas-guide.md", "docs/encryption-guide.md", "nas-server/",
           "docs/i18n/", "LICENSE", "NOTICE", "THIRD-PARTY.md")
OTHER_SEGMENTS = {"windows", "android", "win", "win32", "win64", "msvc", "mingw", "wix", "nsis", "gradle"}
OTHER_SUFFIXES = (".ps1", ".bat", ".cmd", ".nsi", ".iss", ".rc", ".ico", ".manifest", ".java", ".kt", ".kts", ".gradle",
                  ".aidl")


class Failure(Exception):
    pass


# ---------------------------------------------------------------- git and gh

class Repo:
    def __init__(self, root):
        self.root = root

    def git(self, *args, ok=(0,)):
        r = subprocess.run(["git", "-C", self.root, *args], capture_output=True, text=True)
        if r.returncode not in ok:
            raise Failure("git %s: %s" % (" ".join(args), r.stderr.strip()))
        return r.stdout

    def show(self, commit, path):
        r = subprocess.run(["git", "-C", self.root, "show", "%s:%s" % (commit, path)], capture_output=True, text=True)
        return r.stdout if r.returncode == 0 else None

    def files(self, commit):
        return self.git("ls-tree", "-r", "--name-only", commit).splitlines()

    def has(self, commit):
        return subprocess.run(["git", "-C", self.root, "cat-file", "-e", commit + "^{commit}"],
                              capture_output=True).returncode == 0


def gh_json_lines(args):
    r = subprocess.run(["gh", *args], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure("gh %s: %s" % (" ".join(args[:2]), r.stderr.strip()[:300]))
    return [json.loads(l) for l in r.stdout.splitlines() if l.strip()]


# ---------------------------------------------------------------- what belongs where

def other_system(path):
    """True for a file that only the Windows or Android programs use (by its folder, name or kind)."""
    parts = path.split("/")
    if any(p.lower() in OTHER_SEGMENTS or re.search(r"(?i)(^|[-_])(windows|android|win32|win64)([-_]|$)", p) for p in parts[:-1]):
        return True
    name = parts[-1]
    stem = name.rsplit(".", 1)[0]
    if re.match(r"(Win|Windows|Android)(?=[A-Z0-9_-])", name) or re.match(r"(?i)(win|win32|win64|windows|android)[-_]", name):
        return True
    if re.match(r"(?i)android", name) or re.search(r"(?i)[-_](windows|android|win32|win64)(?=[-_.]|$)", stem):
        return True
    if re.search(r"[a-z](Win|Windows|Android)$", stem):   # CrashGuardWin.cpp, KeepAliveAndroid.cpp
        return True
    return name.lower().endswith(OTHER_SUFFIXES)


def program_file(path):
    return (path in PROGRAM or any(p.endswith("/") and path.startswith(p) for p in PROGRAM)) and not other_system(path)


def covers(pattern, path):
    pattern = pattern.strip()
    if pattern.endswith("/"):
        return path.startswith(pattern)
    return path == pattern or fnmatch.fnmatchcase(path, pattern)


# ---------------------------------------------------------------- entries

def parse_entry(text):
    """An entry file: "key: value" lines, a blank line, then one to three sentences. Returns (entry, problems)."""
    head, _, body = text.replace("\r\n", "\n").partition("\n\n")
    e = {"kind": "", "areas": [], "files": [], "suites": [], "state": "", "text": " ".join(body.split())}
    problems = []
    for line in head.splitlines():
        if not line.strip():
            continue
        key, sep, value = line.partition(":")
        key = key.strip().lower()
        if not sep or key not in ("kind", "areas", "files", "suites", "state"):
            problems.append("unknown line: %s" % line.strip()[:60])
            continue
        if key in ("areas", "files", "suites"):
            e[key] = [v.strip() for v in value.split(",") if v.strip()]
        else:
            e[key] = value.strip().lower()
    if e["kind"] not in KINDS:
        problems.append("kind must be one of %s" % ", ".join(KINDS))
    if not e["areas"] or any(a not in AREAS for a in e["areas"]):
        problems.append("areas must be one or more of %s" % ", ".join(AREAS))
    if not e["files"]:
        problems.append("files: none named")
    if e["state"] not in STATES:
        problems.append("state must be finished or unfinished")
    elif e["kind"] == "defect" and e["state"] == "finished":
        e["kind"] = "fixed"   # the form of this line's entries up to 0.110.0; new ones say fixed
    n = len(re.findall(r"[.!?](?=\s|$)", e["text"]))
    if not 1 <= n <= 3:
        problems.append("the text has %d sentences (one to three)" % n)
    return e, problems


def entry_status(e, results):
    if e["state"] == "unfinished":
        return "unfinished"
    if e["suites"] and all(results.get(s, {}).get("state") == "passed" for s in e["suites"]):
        return "verified"
    return "untested"


# ---------------------------------------------------------------- suites

def runner_suites(text):
    """Suite IDs of tools/run-all-tests.sh -> its program (qb_<target>) or Python file."""
    lines = (text or "").splitlines()
    out, i = {}, 0
    expanded = []
    while i < len(lines):
        m = re.match(r"\s*for (\w+) in ([^;]+); do\s*(#.*)?$", lines[i])
        if m:
            body, i = [], i + 1
            while i < len(lines) and not re.match(r"\s*done\b", lines[i]):
                body.append(lines[i])
                i += 1
            for v in m.group(2).split():
                expanded += [b.replace("${%s}" % m.group(1), v).replace("$" + m.group(1), v) for b in body]
        else:
            expanded.append(lines[i])
        i += 1
    for line in expanded:
        m = re.match(r"\s*(run|runx)\s+([A-Za-z0-9_]+)\s+(.*)$", line)
        if not m:
            continue
        rest = m.group(3)
        t = re.search(r"\$B/tests/(qb_\w+)", rest)
        p = re.search(r"(tests/\S+\.py)", rest)
        out[m.group(2)] = ("target", t.group(1)) if t else ("python", p.group(1)) if p else ("other", "")
    return out


def tablet_suites(text):
    """Suite IDs of packaging/android/android-tests.sh's SUITES (the Android line since 0.109.0) -> its program (qb_<id>_tests;
    qb_tests itself)."""
    m = re.search(r'^SUITES="([^"]*)"', text or "", re.M)
    return {sid: ("target", "qb_tests" if sid == "qb_tests" else "qb_%s_tests" % sid) for sid in (m.group(1).split() if m else [])}


def cmake_targets(text):
    out = {}
    for m in re.finditer(r"add_executable\(\s*(qb_\w+)\s+([^)]*)\)", text or "", re.S):
        out[m.group(1)] = {"tests/" + s for s in m.group(2).split()
                           if not s.startswith("$") and re.search(r"\.(cpp|h|c|qrc)$", s)}
    return out


def suites_at(repo, commit):
    # the PC runner up to Android 0.108 (and the Linux line), the tablet's runner since Android 0.109.0
    runs = runner_suites(repo.show(commit, "tools/run-all-tests.sh"))
    runs.update(tablet_suites(repo.show(commit, "packaging/android/android-tests.sh")))
    targets = cmake_targets(repo.show(commit, "tests/CMakeLists.txt"))
    out = {}
    for sid, (kind, what) in runs.items():
        out[sid] = set(targets.get(what, set())) if kind == "target" else {what} if kind == "python" else set()
    return out


def parse_results(texts):
    """Suite -> {"state": passed|failed|skipped, "note": ...}; a later line of a suite counts over an earlier one."""
    res = {}
    line_re = re.compile(r"(?:^|\s)([A-Za-z0-9_]+) rc=(-?\d+) pass=(\d+) fail=(\d+) time=\S+ ?(.*)$")
    skip_re = re.compile(r"(?:^|\s)([A-Za-z0-9_]+) skipped \(")
    missing_re = re.compile(r"(?:^|\s)([A-Za-z0-9_]+) not built \(")
    for text in texts:
        for raw in text.splitlines():
            line = raw.rstrip()
            m = line_re.search(line)
            if m:
                sid, rc, passed, failed, summary = m.group(1), int(m.group(2)), m.group(3), int(m.group(4)), m.group(5)
                ok = rc == 0 and failed == 0 and summary.startswith("0 failure(s)")
                before = res.get(sid)
                note = "%s checks" % passed
                if ok and before and before["state"] == "failed":
                    note += ", passed when run again"
                if not ok:
                    note = "rc=%d, %d failed: %s" % (rc, failed, summary[:80])
                res[sid] = {"state": "passed" if ok else "failed", "note": note}
                continue
            m = skip_re.search(line)
            if m and m.group(1) not in res:
                res[m.group(1)] = {"state": "skipped", "note": "left out by the run"}
                continue
            m = missing_re.search(line)
            if m:
                res[m.group(1)] = {"state": "failed", "note": "not built"}
    return res


# ---------------------------------------------------------------- dependencies

def pinned_versions(repo, commit):
    """Part -> version, from tools/security-watch.json's pins (the file and pattern of each part) at that commit."""
    raw = repo.show(commit, "tools/security-watch.json")
    try:
        sw = json.loads(raw) if raw else {}
    except ValueError:
        sw = {}
    out = {}
    for c in [sw.get("qt")] + list(sw.get("components") or []):
        if not isinstance(c, dict) or not c.get("name"):
            continue
        pins = c.get("pin")
        pins = pins if isinstance(pins, list) else [pins] if pins else []
        if any(other_system(p.get("file") or "") for p in pins):
            continue
        version = None
        for p in pins:
            text = repo.show(commit, p["file"]) if p.get("file") else None
            m = re.search(p.get("pattern", "(?!)"), text) if text is not None else None
            if m:
                version = m.group(1)
                break
        if not pins:
            version = c.get("version")
        if version:
            out[c["name"]] = (version, pins[0]["file"] if pins else "tools/security-watch.json")
    return out


def crate_versions(repo, commit):
    out = {}
    for f in repo.files(commit):
        if not f.endswith("Cargo.lock") or other_system(f):
            continue
        crates = {}
        for m in re.finditer(r'\[\[package\]\]\s*\nname = "([^"]+)"\s*\nversion = "([^"]+)"', repo.show(commit, f) or ""):
            crates.setdefault(m.group(1), set()).add(m.group(2))
        out[f] = crates
    return out


def dependency_lines(repo, old, new):
    lines = []
    a = pinned_versions(repo, old) if old else {}
    b = pinned_versions(repo, new)
    for name in sorted(set(a) | set(b), key=str.lower):
        if name in a and name in b and a[name][0] != b[name][0]:
            lines.append("- Changed: %s %s -> %s (%s)" % (name, a[name][0], b[name][0], b[name][1]))
        elif name in b and name not in a:
            lines.append("- Added: %s %s (%s)" % (name, b[name][0], b[name][1]))
        elif name in a and name not in b:
            lines.append("- Removed: %s %s (%s)" % (name, a[name][0], a[name][1]))
    ca = crate_versions(repo, old) if old else {}
    cb = crate_versions(repo, new)
    for lock in sorted(set(ca) | set(cb)):
        x, y = ca.get(lock, {}), cb.get(lock, {})
        for crate in sorted(set(x) | set(y)):
            vx, vy = ", ".join(sorted(x.get(crate, ()))), ", ".join(sorted(y.get(crate, ())))
            if vx and vy and vx != vy:
                lines.append("- Changed: crate %s %s -> %s (%s)" % (crate, vx, vy, lock))
            elif vy and not vx:
                lines.append("- Added: crate %s %s (%s)" % (crate, vy, lock))
            elif vx and not vy:
                lines.append("- Removed: crate %s %s (%s)" % (crate, vx, lock))
    return lines


# ---------------------------------------------------------------- releases and issues

def load_releases(args):
    if args.releases_json:
        with open(args.releases_json, encoding="utf-8") as f:
            return json.load(f)
    return gh_json_lines(["api", "--paginate", "repos/%s/releases?per_page=100" % args.repo, "--jq",
                          ".[] | {tag_name, draft, published_at, created_at, assets: [.assets[] | {name}]}"])


def release_commit(repo, args, rel):
    if rel.get("commit"):
        return rel["commit"]
    tag = rel["tag_name"]
    r = subprocess.run(["git", "-C", repo.root, "rev-parse", "-q", "--verify", "refs/tags/%s^{commit}" % tag],
                       capture_output=True, text=True)
    if r.returncode == 0:
        return r.stdout.strip()
    return gh_json_lines(["api", "repos/%s/commits/%s" % (args.repo, tag), "--jq", "{sha}"])[0]["sha"]


def previous_release(repo, args, releases, commit):
    def when(r):
        return r.get("published_at") or r.get("created_at") or ""
    own = [r for r in releases if r.get("tag_name") == args.tag]
    limit = when(own[0]) if own and when(own[0]) else datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    cands = [r for r in releases
             if not r.get("draft") and r.get("tag_name") != args.tag and TAG_RE.match(r.get("tag_name", ""))
             and any(file_names.kind(a.get("name") if isinstance(a, dict) else a) in (("linux", "full"), ("linux", "small")) for a in r.get("assets", []))
             and when(r) and when(r) < limit]
    for r in sorted(cands, key=when, reverse=True):
        c = release_commit(repo, args, r)
        if c and c != commit:
            if not repo.has(c):
                repo.git("fetch", "-q", "origin", c, ok=(0, 1, 128))
            return r["tag_name"], c
    return None, None


def load_issues(args):
    if args.issues_json:
        with open(args.issues_json, encoding="utf-8") as f:
            return json.load(f), None
    try:
        return gh_json_lines(["api", "--paginate", "repos/%s/issues?state=open&labels=bug&per_page=100" % args.repo,
                              "--jq", ".[] | select(.pull_request | not) | {number, title}"]), None
    except Failure as e:
        return [], str(e)


# ---------------------------------------------------------------- the document

def version_of(repo, commit):
    cml = repo.show(commit, "CMakeLists.txt") or ""
    # (the Android line since 0.109.0: its own lines; earlier and in the Linux line: APP_VERSION's)
    v = re.search(r'set\(APP_VERSION_ANDROID\s+"([^"$]*)"', cml) or re.search(r'set\(APP_VERSION\s+"([^"$]*)"', cml)
    lab = re.search(r'set\(APP_VERSION_LABEL_ANDROID\s+"([^"$]*)"', cml) or re.search(r'set\(APP_VERSION_LABEL\s+"([^"$]*)"', cml)
    return (v.group(1) if v else "?"), (lab.group(1) if lab else "")


def when_of(repo, commit):
    t = int(repo.git("show", "-s", "--format=%ct", commit).strip())
    return datetime.datetime.fromtimestamp(t, datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC")


def code(s):
    return "`%s`" % s.replace("`", "'")


def build(args):
    repo = Repo(args.root)
    commit = repo.git("rev-parse", args.commit + "^{commit}").strip()
    releases = load_releases(args)
    prev_tag, prev = previous_release(repo, args, releases, commit)
    base = prev or EMPTY_TREE
    version, label = version_of(repo, commit)
    count = repo.git("rev-list", "--count", "%s..%s" % (prev, commit) if prev else commit).strip()

    changed = {}   # path -> A/M/D
    for line in repo.git("diff", "--name-status", "--no-renames", base, commit).splitlines():
        st, _, path = line.partition("\t")
        changed[path] = st[:1]
    file_commits = {}
    if prev:
        log = repo.git("log", "--format=@@%h %s", "--name-only", "--no-renames", "%s..%s" % (prev, commit))
    else:
        log = repo.git("log", "--format=@@%h %s", "--name-only", "--no-renames", commit)
    cur = None
    for line in log.splitlines():
        if line.startswith("@@"):
            cur = line[2:]
        elif line.strip() and cur:
            file_commits.setdefault(line.strip(), []).append(cur)

    # entries added or changed in the range, read at the source commit
    entries, invalid, used = [], [], []
    for path in sorted(p for p, st in changed.items() if p.startswith(ENTRY_DIR) and p.endswith(".md")
                       and st in "AMT" and p != ENTRY_DIR + "README.md"):
        e, problems = parse_entry(repo.show(commit, path) or "")
        e["id"] = path[len(ENTRY_DIR):-3]
        used.append(path)
        if problems:
            invalid.append((path, problems))
        entries.append(e)

    results = parse_results(args.results_text) if args.kind == "tested" else {}
    universe_new = suites_at(repo, commit)
    universe_old = suites_at(repo, prev) if prev else {}
    for e in entries:
        e["status"] = entry_status(e, results)

    out = []
    shown = version + (" " + label if label else "")
    out.append("# Quillbinder %s (Linux)" % shown)
    out.append("")
    out.append("| | |")
    out.append("|---|---|")
    out.append("| Version | %s |" % shown)
    out.append("| Release | %s |" % args.kind)
    out.append("| Tag | %s |" % args.tag)
    out.append("| Source commit | %s, %s |" % (commit, when_of(repo, commit)))
    out.append("| Previous release | %s |" % ("%s, %s" % (prev_tag, prev) if prev else "none (the range starts at the first commit)"))
    out.append("| Commits | %s |" % count)
    out.append("")

    def entry_line(e, full=True):
        s = "- **%s** (%s): %s" % (e["id"], e["status"], e["text"])
        if full:
            s += " Files: %s." % ", ".join(code(f) for f in e["files"])
            s += " Suites: %s." % (", ".join(e["suites"]) if e["suites"] else "none")
        return s

    # 1
    out.append(HEADINGS[0])
    for kind in ("added", "changed", "fixed", "removed"):
        out.append("")
        out.append("### " + kind.capitalize())
        rows = [entry_line(e) for e in entries if e["kind"] == kind]
        out += rows or ["None."]
    out.append("")
    # 2
    out.append(HEADINGS[1])
    for key, title in AREA_TITLES:
        out.append("")
        out.append("### " + title)
        rows = [entry_line(e, False) for e in entries if key in e["areas"]]
        out += rows or ["None."]
    out.append("")
    # 3
    out.append(HEADINGS[2])
    out.append("")
    out += dependency_lines(repo, prev, commit) or ["None."]
    out.append("")
    # 4
    out.append(HEADINGS[3])
    out.append("")
    added = sorted(set(universe_new) - set(universe_old))
    removed = sorted(set(universe_old) - set(universe_new))
    changed_suites = sorted(s for s in set(universe_new) & set(universe_old)
                            if universe_new[s] != universe_old[s] or any(f in changed for f in universe_new[s]))
    owned = set().union(*universe_new.values(), *universe_old.values()) if (universe_new or universe_old) else set()
    loose = sorted(p for p in changed if p.startswith("tests/") and p not in owned and not other_system(p))
    out.append("- Added: %s" % (", ".join(added) or "none"))
    out.append("- Changed: %s" % (", ".join(changed_suites) or "none"))
    out.append("- Removed: %s" % (", ".join(removed) or "none"))
    out.append("- Other test files changed: %s" % (", ".join(code(p) for p in loose) or "none"))
    out.append("")
    # 5
    out.append(HEADINGS[4])
    out.append("")
    bad = []
    if args.kind == "untested":
        out.append("- Start test: %s" % args.start_test)
        out.append("- No suites run.")
    else:
        names = sorted(set(universe_new) | set(results))
        if not results:
            out.append("- No suite results were found for this run.")
        out.append("")
        out.append("| Suite | Result | Note |")
        out.append("|---|---|---|")
        for s in names:
            r = results.get(s, {"state": "skipped", "note": "not in this run"})
            out.append("| %s | %s | %s |" % (s, r["state"], r["note"].replace("|", "/")))
            if r["state"] != "passed":
                bad.append((s, r))
    out.append("")
    # 6
    out.append(HEADINGS[5])
    out.append("")
    gaps = ["- Entry %s: %s" % (e["id"], e["status"]) for e in entries if e["status"] != "verified"]
    progs = sorted(p for p in changed if program_file(p))
    covered = {p for p in progs if any(covers(pat, p) for e in entries for pat in e["files"])}
    uncovered = [p for p in progs if p not in covered]
    gaps += ["- File without an entry: %s" % code(p) for p in uncovered]
    out += gaps or ["None."]
    out.append("")
    # 7
    out.append(HEADINGS[6])
    out.append("")
    issues, issue_error = load_issues(args)
    rows = ["- Issue #%s: %s" % (i["number"], " ".join(str(i["title"]).split())) for i in issues]
    if issue_error:
        rows.append("- The open issues could not be read: %s" % issue_error)
    if args.kind == "untested":
        rows.append("- No suites run (untested release).")
    rows += ["- Suite %s: %s (%s)" % (s, r["state"], r["note"]) for s, r in bad]
    rows += [entry_line(e) for e in entries if e["kind"] == "defect"]
    rows += ["- Entry file %s cannot be read as an entry: %s" % (code(p), "; ".join(pr)) for p, pr in invalid]
    out += rows or ["None."]
    out.append("")
    # 8
    out.append(HEADINGS[7])
    out.append("")
    rows = []
    for p in uncovered:
        commits = file_commits.get(p, [])
        rows.append("- %s (%s): %s" % (code(p), {"A": "added", "D": "removed"}.get(changed[p], "changed"),
                                         "; ".join(commits) if commits else "no commit found"))
    out += rows or ["None."]
    out.append("")
    if issue_error:
        print("::warning::release-handover: %s" % issue_error, file=sys.stderr)
    return "\n".join(out), used


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--tag")
    ap.add_argument("--commit")
    ap.add_argument("--kind", choices=("tested", "untested"))
    ap.add_argument("--results", action="append", default=[])
    ap.add_argument("--start-test", default="passed", choices=("passed", "failed"))
    ap.add_argument("--out", default="RELEASE_HANDOVER.md")
    ap.add_argument("--used-entries")
    ap.add_argument("--repo", default=os.environ.get("GH_REPO") or os.environ.get("GITHUB_REPOSITORY") or "")
    ap.add_argument("--root", default=os.getcwd())
    ap.add_argument("--releases-json")
    ap.add_argument("--issues-json")
    ap.add_argument("--check-entries", action="store_true",
                    help="only check the entry files in handover/ of the work tree; prints the problems")
    args = ap.parse_args(argv)
    if args.check_entries:
        bad = 0
        folder = os.path.join(args.root, ENTRY_DIR)
        for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
            if not name.endswith(".md") or name == "README.md":
                continue
            with open(os.path.join(folder, name), encoding="utf-8") as f:
                _, problems = parse_entry(f.read())
            for p in problems:
                print("%s%s: %s" % (ENTRY_DIR, name, p))
                bad += 1
        return 1 if bad else 0
    if not (args.tag and args.commit and args.kind):
        ap.error("--tag, --commit and --kind are needed")
    args.results_text = []
    for path in args.results:
        if os.path.exists(path):
            with open(path, encoding="utf-8", errors="replace") as f:
                args.results_text.append(f.read())
    try:
        text, used = build(args)
    except Failure as e:
        print("release-handover: %s" % e, file=sys.stderr)
        return 1
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(text)
    if args.used_entries:
        with open(args.used_entries, "w", encoding="utf-8") as f:
            f.write("".join(p + "\n" for p in used))
    print("release-handover: %s (%d entries)" % (args.out, len(used)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
