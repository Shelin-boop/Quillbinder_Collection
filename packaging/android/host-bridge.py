#!/usr/bin/env python3
"""The test machine's programs for the suites on the emulated tablet (Android 0.106.0, item 340).

The tablet has no Python, so a suite that runs one of the repository's Python tools on Linux (make-package.py,
download-page.py ...) asks this bridge instead (tests/qbtest_host.h): it writes <dev>/host/req-<id>.json with the program, its
arguments, the directory it runs in and the environment variables it set. The bridge copies every argument that names a path of
the tablet to this machine (the source folder of the suite is this checkout), runs the program here, copies back what it made or
changed there, and answers with <dev>/host/res-<id>.json (the exit code and the output). Only python3 is run.

  host-bridge.py <adb> <dev folder on the tablet> <checkout> <stop file>     (runs until the stop file appears)

Written for the system test only.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

ADB, DEV, REPO, STOP = sys.argv[1:5]
HOST = DEV + "/host"
SOURCE = DEV + "/source"
LOG = open(os.path.join(os.path.dirname(STOP), "st-host-bridge.log"), "a", encoding="utf-8")


def adb(*args, check=False, data=None):
    r = subprocess.run([ADB, *args], capture_output=True, input=data, timeout=300)
    if check and r.returncode != 0:
        raise RuntimeError("adb %s: %s" % (" ".join(args[:3]), r.stderr.decode(errors="replace")[:200]))
    return r


def sh(cmd):
    return adb("shell", cmd).stdout.decode(errors="replace").replace("\r", "")


def kind(path):
    """'d', 'f' or '' for a path of the tablet"""
    return sh("if [ -d '%s' ]; then echo d; elif [ -e '%s' ]; then echo f; fi" % (path, path)).strip()


def handle(req_name, work):
    rid = req_name[len("req-"):-len(".json")]
    local = os.path.join(work, req_name)
    adb("pull", HOST + "/" + req_name, local)
    req = json.load(open(local, encoding="utf-8"))
    mirror = os.path.join(work, "m-" + rid)
    mapped = {}   # tablet path -> (host path, kind at the start)

    def host_path(p):
        if not isinstance(p, str) or not p.startswith("/"):
            return p
        if p == SOURCE or p.startswith(SOURCE + "/"):
            return REPO + p[len(SOURCE):]
        for tab, (h, _) in mapped.items():
            if p == tab or p.startswith(tab + "/"):
                return h + p[len(tab):]
        k = kind(p)
        h = mirror + p
        if k == "d":
            os.makedirs(os.path.dirname(h), exist_ok=True)
            adb("pull", p, os.path.dirname(h))
        elif k == "f":
            os.makedirs(os.path.dirname(h), exist_ok=True)
            adb("pull", p, h)
            # (Android 0.109.0) a program the suite made (v0913's stand-in for readelf) runs here as there: its mode comes along
            mode = sh("stat -c %%a '%s' 2>/dev/null" % p).strip()
            if re.fullmatch(r"[0-7]{3,4}", mode) and os.path.isfile(h):
                os.chmod(h, int(mode, 8))
        else:
            os.makedirs(os.path.dirname(h), exist_ok=True)
        mapped[p] = (h, k)
        return h

    program = req.get("program", "")
    # Python (the repository's tools) and openssl (the keys the release workflow makes with it), nothing else
    tool = os.path.basename(program)
    if tool not in ("python3", "python", "openssl"):
        return rid, 127, "host-bridge: only python3 and openssl run here, not %s\n" % program
    tool = "openssl" if tool == "openssl" else "python3"
    args = [host_path(a) for a in req.get("args", [])]
    env = dict(os.environ)
    for k, v in (req.get("env") or {}).items():
        env[k] = host_path(v)
    cwd = host_path(req.get("cwd") or SOURCE)
    if not os.path.isdir(cwd):
        cwd = REPO
    try:
        r = subprocess.run([tool, *args], cwd=cwd, env=env, capture_output=True, timeout=int(req.get("timeout", 120000)) // 1000 + 30)
        rc, out = r.returncode, (r.stdout + r.stderr).decode(errors="replace")
    except subprocess.TimeoutExpired:
        rc, out = 124, "host-bridge: the program did not end in time\n"
    # back to the tablet: every mapped path that exists here now (made or changed by the program), owned as its folder there is
    for tab, (h, _k) in sorted(mapped.items()):
        if not os.path.exists(h):
            continue
        parent = os.path.dirname(tab)
        if os.path.isdir(h):
            sh("mkdir -p '%s'" % tab)
            adb("push", h + "/.", tab + "/")
        else:
            sh("mkdir -p '%s'" % parent)
            adb("push", h, tab)
        sh("o=$(stat -c %%u:%%g '%s'); chown -R $o '%s'; restorecon -R '%s' 2>/dev/null" % (parent, tab, tab))
    # the program's own words name the paths of this machine: the tablet's again
    for tab, (h, _k) in mapped.items():
        out = out.replace(h, tab)
    out = out.replace(REPO, SOURCE)
    return rid, rc, out


def main():
    work = tempfile.mkdtemp(prefix="qb-host-bridge-")
    sh("mkdir -p '%s'" % HOST)
    done = set()
    while not os.path.exists(STOP):
        names = [n.strip() for n in sh("ls '%s' 2>/dev/null" % HOST).split("\n")]
        for n in names:
            if not (n.startswith("req-") and n.endswith(".json")) or n in done:
                continue
            done.add(n)
            t = time.time()
            try:
                rid, rc, out = handle(n, work)
            except Exception as e:   # the suite gets an answer whatever went wrong here
                rid, rc, out = n[4:-5], 125, "host-bridge: %s\n" % e
            res = os.path.join(work, "res-%s.json" % rid)
            json.dump({"rc": rc, "out": out}, open(res, "w", encoding="utf-8"))
            adb("push", res, HOST + "/res-%s.part" % rid)
            sh("mv '%s/res-%s.part' '%s/res-%s.json'; rm -f '%s/%s'" % (HOST, rid, HOST, rid, HOST, n))
            LOG.write("%s rc=%d %.1f s\n" % (n, rc, time.time() - t))
            LOG.flush()
        time.sleep(1.5)
    shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
