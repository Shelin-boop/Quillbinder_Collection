#!/usr/bin/env python3
"""The record of a finished Windows test run, for the gate of the test runs (tools/release-gate.py; 2026-12-23).

The owner's rule (2026-12-23): a complete test run is needed only when the software itself changed. A test that was wrong is
corrected and runs again alone; the complete run before it keeps counting for everything else. For that every run of
windows-dev.yml (the suites) and windows-system-test.yml (the cases) leaves one line that says what ran and what failed, as the
file "record.txt" in its artifact "windows-suites-record" or "windows-system-record" (kept 90 days). The Windows workflows may not
write to the repository, so the records are not on a branch as they are for Linux and Android.

  tools/windows-test-record.py suites <summary.txt> [--selection "<names>"]    the line of a development build
  tools/windows-test-record.py system <campaign.txt or folder> [--selection "<ids>"]   the line of a system test: the campaign's
        accounting, or the folder with the results of the named cases
  tools/windows-test-record.py fetch suites|system <folder>   the records of the earlier runs into <folder>/FULL and
        <folder>/RERUNS, oldest first, and the commits of the runs that are still going into <folder>/GOING

suites and system take the run from GITHUB_SHA, GITHUB_RUN_ID and GITHUB_RUN_ATTEMPT and ask GitHub for its steps (GH_TOKEN,
actions: read); --jobs <file> reads them from a file instead. Names that are no suites or cases:

  program, layout, setup   the checks of the program, its folder and its setup program (packaging/windows/win-check.sh,
                           win-check-layout.sh, win-setup.sh)
  steps                    the other steps of the development build (the exchange with Linux, printing, recovery ...)
  offline                  the cases without a network, and any other step of the system test that failed
"""
import argparse
import io
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
WORKFLOWS = {"suites": "windows-dev.yml", "system": "windows-system-test.yml"}
CHECKS = ("program", "layout", "setup")
BUILD_STEP = "Build and verify Windows development candidate"
CASE_STEPS = ("Execute system and usability shard", "Account for every registered case on the RC10 Windows candidate")
OFFLINE_STEP = "Offline author workflow with outbound traffic blocked for both executables"
KEEP = 60


def gh(path, binary=False):
    r = subprocess.run(["gh", "api", path], capture_output=True)
    if r.returncode:
        sys.exit("GitHub did not answer: " + r.stderr.decode("utf-8", "replace").strip()[:300])
    return r.stdout if binary else json.loads(r.stdout)


def steps_of(jobs, prefix):
    """[(name, conclusion)] of the steps of the jobs whose name begins with prefix."""
    return [(s.get("name", ""), s.get("conclusion")) for job in jobs.get("jobs", []) if job.get("name", "").startswith(prefix)
            for s in job.get("steps") or []]


def runner_suites():
    """The names of the suites of a complete run, as packaging/windows/win-tests.sh prints them."""
    text = (HERE.parent / "packaging/windows/win-tests.sh").read_text(encoding="utf-8")
    targets = " ".join(re.search(r'^%s="([^"]*)"' % v, text, re.M).group(1) for v in ("SUITES", "EXPLORE")).split()
    return [t if t == "qb_tests" else t.removeprefix("qb_").removesuffix("_tests") for t in targets]


def suites(summary, selection, steps):
    """(the names that ran, the names that failed): "missing-build:1" when the program or its checks were not finished."""
    ran, bad = [], []
    for line in summary.splitlines():
        m = re.match(r"^(\w+) rc=(\S+)(?: pass=(\d+) fail=(\d+) time=\S+ (.*))?", line)
        if not m:
            continue
        ran.append(m[1])
        clean = m[2] == "0" and m[3] not in (None, "0") and m[4] == "0" and re.match(r"0 failure\(s\)", m[5])
        if not clean:
            bad.append(m[1])
    result = (re.findall(r"^result: (.*)$", summary, re.M) or [""])[-1].strip()
    checks = re.match(r"built, checks failed \(program (\d+), layout (\d+), setup (\d+), tests (\d+)\)", result)
    if not checks and not re.match(r"ok$|partial ok \(|checks passed, explore suites with failures", result):
        return [], ["missing-build:1"]
    names = selection or runner_suites() + list(CHECKS) + ["steps"]
    ran += [c for c in CHECKS if c == "program" or c in names]
    if checks:
        bad += [c for c, rc in zip(CHECKS, checks.groups()) if rc != "0"]
    bad += [n for n in names if n not in ran and n != "steps"]
    # the steps beside the build; the build's own when it failed for nothing that has a name
    failed = [n for n, c in steps if c not in ("success", "skipped", None)]
    ran.append("steps")
    if [n for n in failed if n != BUILD_STEP] or (failed and not bad) or not steps:
        bad.append("steps")
    return ran, bad


def system(source, selection, steps):
    """(the names that ran, the names that failed) of the campaign's accounting, or of a folder with the named cases."""
    accepted = runpy.run_path(str(HERE / "windows-system-verdict.py"))["accepted"]
    ran, bad = [], []
    if source.is_dir():
        classify = runpy.run_path(str(HERE / "windows-system-audit.py"))["classify"]
        for line in sorted(source.rglob("system-results/*/result.line")):
            cid = line.parent.name
            ran.append(cid)
            if not accepted(cid, ",".join(classify(line.parent, cid)) or "clean"):
                bad.append(cid)
        bad += [c for c in selection if c not in ran and c != "offline"]
    else:
        text = source.read_text(encoding="utf-8", errors="replace") if source.is_file() else ""
        for line in text.splitlines():
            m = re.match(r"^CASE \d+ (\S+) (\S+)$", line)
            if m:
                if "missing-result" not in m[2].split(","):
                    ran.append(m[1])
                if not accepted(m[1], m[2]):
                    bad.append(m[1])
        # a machine that was lost has its cases above as "missing-result"; what does not add up otherwise has no name
        passed, lines = runpy.run_path(str(HERE / "windows-system-verdict.py"))["verdict"](text)
        if not passed and not bad:
            bad.append("missing-accounting:1")
    offline = [c for n, c in steps if n == OFFLINE_STEP and c not in ("skipped", None)]
    others = [n for n, c in steps if c not in ("success", "skipped", None) and n not in CASE_STEPS]
    if offline:
        ran.append("offline")
    if others or not steps or (not offline and (not source.is_dir() or "offline" in selection)):
        bad.append("offline")
    return ran, bad


def record(kind, complete, ran, bad, env):
    ran, bad = list(dict.fromkeys(ran)), list(dict.fromkeys(bad))
    return " ".join([f"sha={env['GITHUB_SHA']}", "status=done", f"kind={kind}", "all=" + ("yes" if complete else "no"),
                     f"failed={len(bad)}", "failedcases=" + ",".join(bad), ("ran=" if complete else "cases=") + ",".join(ran),
                     f"run={env['GITHUB_RUN_ID']}"])


def fetch(kind, folder, repo, own):
    """The records of the runs of this repository, by the artifact's name; each line must name the run and commit it is from."""
    folder.mkdir(parents=True, exist_ok=True)
    found = gh(f"repos/{repo}/actions/artifacts?name=windows-{kind}-record&per_page=100")["artifacts"]
    lines = {"FULL": [], "RERUNS": []}
    for a in sorted((a for a in found if not a["expired"]), key=lambda a: a["created_at"], reverse=True)[:KEEP]:
        run = a.get("workflow_run") or {}
        if run.get("head_repository_id") != run.get("repository_id"):
            continue   # a run of a copy of the repository
        with zipfile.ZipFile(io.BytesIO(gh(f"repos/{repo}/actions/artifacts/{int(a['id'])}/zip", binary=True))) as z:
            line = z.read("record.txt").decode("utf-8", "replace").strip()
        said = dict(w.split("=", 1) for w in line.split() if "=" in w)
        if "\n" in line or said.get("sha") != run.get("head_sha") or said.get("run") != str(run.get("id")):
            print(f"the record of run {run.get('id')} does not fit its run: left out", file=sys.stderr)
            continue
        lines["FULL" if said.get("all") == "yes" else "RERUNS"].insert(0, line)
    for name, text in lines.items():
        (folder / name).write_text("".join(t + "\n" for t in text), encoding="utf-8")
    going = []
    for run in gh(f"repos/{repo}/actions/workflows/{WORKFLOWS[kind]}/runs?per_page=50")["workflow_runs"]:
        title = run.get("display_title") or ""
        chosen = ": only " in title or (title.startswith("[") and not title.startswith("[system-test]"))
        if run["status"] != "completed" and str(run["id"]) != own and not chosen:
            going.append(run["head_sha"])
    (folder / "GOING").write_text(" ".join(dict.fromkeys(going)) + "\n", encoding="utf-8")
    print(f"{kind}: {len(lines['FULL'])} complete runs and {len(lines['RERUNS'])} of named tests on record, {len(set(going))} still going",
          file=sys.stderr)


def main(argv):
    ap = argparse.ArgumentParser(description="The record of a finished Windows test run.")
    ap.add_argument("command", choices=("suites", "system", "fetch"))
    ap.add_argument("what")
    ap.add_argument("folder", nargs="?")
    ap.add_argument("--selection", default="")
    ap.add_argument("--jobs", default="")
    a = ap.parse_args(argv)
    env = os.environ
    if a.command == "fetch":
        if a.what not in WORKFLOWS or not a.folder:
            ap.error("fetch suites|system <folder>")
        fetch(a.what, Path(a.folder), env["GITHUB_REPOSITORY"], env.get("GITHUB_RUN_ID", ""))
        return 0
    if a.jobs:
        jobs = json.loads(Path(a.jobs).read_text(encoding="utf-8"))
    else:
        jobs = gh(f"repos/{env['GITHUB_REPOSITORY']}/actions/runs/{env['GITHUB_RUN_ID']}/attempts/{env.get('GITHUB_RUN_ATTEMPT', '1')}"
                  "/jobs?per_page=100")
    selection = a.selection.replace(",", " ").split()
    steps = steps_of(jobs, "build")
    if a.command == "suites":
        path = Path(a.what)
        ran, bad = suites(path.read_text(encoding="utf-8", errors="replace").replace("\r", "") if path.is_file() else "", selection, steps)
    else:
        ran, bad = system(Path(a.what), selection, steps)
    print(record(a.command, not selection, ran, bad, env))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
