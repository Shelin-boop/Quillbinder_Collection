#!/usr/bin/env python3
"""Suite secwatch (2026-11-21): the security watch (tools/security-watch.py, tools/security-watch.json,
.github/workflows/security-watch.yml), offline. The network is replaced by answers made up here in the forms of the
real sources; the run's decisions (what is reported, what is not, when the run fails) are checked, and the watch
list's versions are compared with the files the build takes them from.

  python3 -I tests/security_watch_tests.py
"""
import importlib.util
import io
import json
import os
import re
import sys
import time
from contextlib import redirect_stdout

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("secwatch", os.path.join(ROOT, "tools", "security-watch.py"))
sw = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sw)

FAILS = 0


def check(name, ok, detail=""):
    global FAILS
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f": {detail}"))
    if not ok:
        FAILS += 1


# ---------------------------------------------------------------------------------------------------- pieces
check("versions compare by number", sw.vcmp((6, 12, 0), (6, 9, 5)) > 0 and sw.vcmp((1, 3), (1, 3, 0)) == 0)
check("a version that is not a plain number is not compared", sw.vtuple("1.7.2+really1.7.2-10build3") is None)
comp = {"version": "2.14.3", "tag": "VER-{v}", "sep": "-"}
check("a tag with other separators", sw.tag_of(comp) == "VER-2-14-3"
      and sw.newer_versions(comp, {"VER-2-14-3": "", "VER-2-14-4": "", "VER-2-13-9": ""}) == ["2.14.4"])
comp = {"version": "3.5.9", "tag": "openssl-{v}"}
check("pre-releases and older lines are not newer releases",
      sw.newer_versions(comp, {"openssl-3.5.10": "", "openssl-4.1.0-beta1": "", "openssl-3.4.9": "", "rsaref": ""})
      == ["3.5.10"])
check("ranges as text", sw.text_range("1.9.5", "< 1.9.6") is True and sw.text_range("1.9.6", ">= 1.0, < 1.9.6") is False
      and sw.text_range("1.9.5", "<= main") is None)
check("ranges as bounds", sw.in_range("6.12.0", "6.9.0", below="6.12.1") is True
      and sw.in_range("6.12.0", "4.3.0", below="6.11.2") is False and sw.in_range("6.12.0", "6.12.0") is True)


def rec(cve, sev, ranges, modules=("qtbase",), product="Qt Framework", adp=(), title="A flaw", state="PUBLISHED",
        kind="cvssV4_0"):
    versions = [{"status": "affected", "version": a, "lessThan": b, "versionType": "python"} for a, b in ranges]
    aff = {"vendor": "qt", "product": product, "versions": versions, "defaultStatus": "unaffected"}
    if modules:
        aff["modules"] = list(modules)
    return {"cveMetadata": {"cveId": cve, "state": state},
            "containers": {"cna": {"providerMetadata": {"shortName": "Qt"}, "title": title, "affected": [aff],
                                   "metrics": [{kind: {"baseSeverity": sev}}] if sev else []},
                           "adp": [{"providerMetadata": {"shortName": "CISA-ADP"}, "metrics": list(adp)}]}}


SHIP = {"qtbase", "qtsvg"}
r_yes = rec("CVE-2026-1001", "HIGH", [("6.9.0", "6.12.1")])
check("a record whose range holds our version", sw.record_affects(r_yes, "6.12.0", SHIP) == "yes")
check("a record whose ranges end before our version",
      sw.record_affects(rec("CVE-2026-1002", "HIGH", [("4.3.0", "6.8.9"), ("6.9.0", "6.11.2")]), "6.12.0", SHIP) == "no")
check("a Qt module we do not ship",
      sw.record_affects(rec("CVE-2026-1003", "HIGH", [("6.0.0", "6.13.0")], ("qtquick3d",)), "6.12.0", SHIP) == "other part")
check("another Qt product", sw.record_affects(rec("CVE-2026-1004", "HIGH", [("2.0.0", "9.0.0")], (), "Qt for MCUs"),
                                              "6.12.0", SHIP) == "other part")
r_none = {"containers": {"cna": {"affected": [{"vendor": "n/a", "product": "n/a", "versions": [{"version": "n/a",
                                                                                               "status": "affected"}]}]}}}
check("a record without readable versions counts as not clear", sw.record_affects(r_none, "9.0.2") == "unclear")
r_gh = {"containers": {"cna": {"affected": [{"vendor": "ggml-org", "product": "whisper.cpp",
                                             "versions": [{"version": "< 1.9.6", "status": "affected"}]}]}}}
check("GitHub's form of a range in a record", sw.record_affects(r_gh, "1.9.5") == "yes"
      and sw.record_affects(r_gh, "1.9.6") == "no")
exploited = rec("CVE-2026-1005", "LOW", [("6.0.0", "6.13.0")],
                adp=[{"other": {"type": "ssvc", "content": {"options": [{"Exploitation": "active"}]}}}])
rats = sw.record_ratings(exploited)
check("ratings of the CNA and CISA's 'actively exploited'",
      ("Qt", "LOW", "CVSS 4.0", "maker") in rats and ("CISA-ADP", "EXPLOITED", "SSVC", "other") in rats, rats)
own = {"containers": {"cna": {"providerMetadata": {"shortName": "openssl"},
                              "metrics": [{"other": {"type": "policy", "content": {"text": "Low"}}}]},
                      "adp": [{"providerMetadata": {"shortName": "CISA-ADP"}, "metrics": [{"cvssV3_1": {"baseSeverity": "HIGH"}}]}]}}
check("the maker's own rating decides over CISA's score", [r[1] for r in sw.decisive(sw.record_ratings(own))] == ["LOW"])
check("CISA's score counts where the maker gives none", [r[1] for r in sw.decisive(
    [("CISA-ADP", "HIGH", "CVSS 3.1", "other")])] == ["HIGH"])
check("Ubuntu's priority decides for its packages", [r[1] for r in sw.decisive(
    [("Ubuntu", "LOW", "priority", "maker"), ("NVD", "HIGH", "CVSS 3.1", "maker")])] == ["LOW"])
gdal = {"containers": {"cna": {"affected": [{"vendor": "OSGeo", "product": "gdal",
                                             "versions": [{"version": "0", "lessThan": "3.11.0", "status": "affected"}]}]}}}
ossl = {"containers": {"cna": {"affected": [{"product": "OpenSSL", "versions": [
    {"version": "3.5.0", "lessThan": "3.5.9", "status": "affected"},
    {"version": "1.1.1", "lessThan": "1.1.1zj", "status": "affected"}]}]}}}
check("a bound with letters (OpenSSL's 1.1.1zj) does not make a record unclear",
      sw.record_affects(ossl, "3.5.9", None, "openssl") == "no" and sw.record_affects(ossl, "3.5.8", None, "openssl") == "yes")
old_qt = {"containers": {"cna": {"descriptions": [{"lang": "en", "value": "An issue in HTTP2 in Qt before 5.15.18, "
          "6.x before 6.2.13, 6.3.x through 6.5.x before 6.5.7, and 6.6.x through 6.7.x before 6.7.2."}]}}}
ff = {"containers": {"cna": {"descriptions": [{"lang": "en", "value": "FFmpeg through 9.0.2 has a heap overflow."}]}}}
check("a record without versions whose description names only older fixes is past",
      sw.described_past(old_qt, "6.12.0") and not sw.described_past(old_qt, "6.7.1") and not sw.described_past(ff, "9.0.2"))
check("another project's copy of a part is not the part", sw.record_affects(gdal, "1.3.2", None, "zlib") == "other part")
check("'fixed in' from the ranges", sw.record_fixed(r_yes) == ["6.12.1"])
check("the path of a CVE record", sw.cve_url("CVE-2026-116337").endswith("/cves/2026/116xxx/CVE-2026-116337.json")
      and sw.cve_url("CVE-2021-0007").endswith("/cves/2021/0xxx/CVE-2021-0007.json"))

QT_LIST = """== Qt ==
=== CVE-2026-1001: ===
Impact: Availability. Affected versions: from Qt 5.0.0 to Qt 6.8.9, from Qt 6.9.0 to Qt 6.12.0. Fixed: Qt 6.12.1
=== CVE-2026-1002: ===
Affected versions: from Qt 4.3.0 to Qt 6.8.8, from Qt 6.9.0 to Qt 6.11.1. Fixed: Qt 6.8.9, Qt 6.11.2, Qt 6.12.0
=== CVE-2026-1006: ===
Affected versions: from Qt 6.10.0 to Qt 6.13.2. Fixed: Qt 6.13.3
=== CVE-2026-1007: ===
A flaw in a tool. No versions named here.
=== CVE-2026-1008: ===
A flaw in the network authorization. Fixed: Qt 5.15.17, Qt 6.7.1
"""
cands, total, fixed = sw.qt_list_candidates(QT_LIST, "6.12.0")
check("Qt's list: the entries that may concern our version", total == 5
      and cands == ["CVE-2026-1001", "CVE-2026-1006", "CVE-2026-1007", "CVE-2026-1008"], (total, cands))
check("Qt's list: the versions an entry names as fixed", fixed["CVE-2026-1008"] == ["5.15.17", "6.7.1"]
      and fixed["CVE-2026-1001"] == ["6.12.1"])
adv = {"vulnerabilities": [{"vulnerable_version_range": "<= 1.9.5", "patched_versions": "1.9.6"}]}
check("a GitHub advisory for our version", sw.advisory_affects(adv, "1.9.5") == "yes"
      and sw.advisory_affects(adv, "1.9.6") == "no" and sw.advisory_affects({"vulnerabilities": []}, "1.0") == "unclear")


# ---------------------------------------------------------------------------------------------------- a whole run
WL = {
    "qt": {"name": "Qt", "version": "6.12.0", "repo": "https://github.com/qt/qtbase", "tag": "v{v}", "uses": "the program",
           "modules": ["qtbase", "qtsvg"], "lists": ["https://qt.example/list?action=raw", "https://qt.example/list"],
           "list_min_entries": 4, "tell_when_released": ["6.12.1"]},
    "components": [
        {"name": "FFmpeg", "version": "9.0.2", "repo": "https://github.com/FFmpeg/FFmpeg", "tag": "n{v}",
         "uses": "the media add-ons"},
        {"name": "whisper.cpp", "version": "1.9.5", "repo": "https://github.com/ggml-org/whisper.cpp", "tag": "v{v}",
         "uses": "speech"},
        {"name": "Sonic", "version": "b93885dcb70aae50c6f76b0fe4e0868f029a077e", "repo": "https://github.com/waywardgeek/sonic",
         "tag": "{v}", "commit": True, "uses": "the speed of speech"},
        {"name": "ONNX Runtime", "version": "1.32.0", "repo": "https://central.example/onnxruntime", "tag": "{v}",
         "maven": "com.microsoft.onnxruntime:onnxruntime", "uses": "AI engines"}],
    "ubuntu": {"ecosystem": "Ubuntu:24.04:LTS", "packages": {"libpng1.6": "1.6.43-5ubuntu0.7"}},
    "crates": {"ecosystem": "crates.io", "packages": {"ring": "0.17.13", "tokio": "1.50.0"}},
    # (Android 0.109.1, item 401) the GitHub actions of the workflows
    "actions": {"ecosystem": "GitHub Actions", "packages": {"actions/checkout": "5.1.0", "owner/bad-action": "1.2.0"}},
    "osv_canaries": [{"commit_of": "FFmpeg", "tag": "n4.0"},
                     {"package": {"name": "libpng1.6", "ecosystem": "Ubuntu:24.04:LTS"}, "version": "1.6.0-1"}]}

TAGS = {"https://github.com/qt/qtbase": {"v6.12.0": "q0", "v6.12.1": "q1"},
        "https://github.com/FFmpeg/FFmpeg": {"n9.0.2": "f902", "n4.0": "f400"},
        "https://github.com/ggml-org/whisper.cpp": {"v1.9.5": "w195", "v1.9.6": "w196"}}
RECORDS = {
    "CVE-2026-1001": r_yes,                                                          # High, ours: reported
    "CVE-2026-1006": rec("CVE-2026-1006", "LOW", [("6.10.0", "6.13.3")]),          # ours, but Low: not reported
    "CVE-2026-1007": rec("CVE-2026-1007", "CRITICAL", [("1.0.0", "2.0.0")], (), "Qt Creator"),  # another product
    "CVE-2026-1008": {"cveMetadata": {"state": "PUBLISHED"}, "containers": {"cna": {
        "affected": [{"vendor": "n/a", "product": "n/a", "versions": [{"version": "n/a", "status": "affected"}]}],
        "metrics": [{"cvssV3_1": {"baseSeverity": "CRITICAL"}}]}}},                  # fixed long before ours
    "CVE-2026-2002": {"containers": {"cna": {"providerMetadata": {"shortName": "ffmpeg"}, "affected": [
        {"product": "FFmpeg", "versions": [{"version": "0", "lessThanOrEqual": "9.0.2", "status": "affected"}]}],
        "metrics": [{"other": {"type": "policy", "content": {"text": "Low"}}}]},
        "adp": [{"providerMetadata": {"shortName": "CISA-ADP"}, "metrics": [{"cvssV3_1": {"baseSeverity": "HIGH"}}]}]}},
    "CVE-2026-2003": {"containers": {"cna": {"affected": [
        {"product": "gdal", "versions": [{"version": "0", "lessThan": "3.11.0", "status": "affected"}]}],
        "metrics": [{"cvssV3_1": {"baseSeverity": "HIGH"}}]}}},
    "CVE-2026-2001": {"containers": {"cna": {"title": "FFmpeg overflow", "affected": [], "metrics": []},
                                     "adp": [{"providerMetadata": {"shortName": "CISA-ADP"},
                                              "metrics": [{"cvssV3_1": {"baseSeverity": "HIGH"}}]}]}},
    "CVE-2026-3001": {"containers": {"cna": {"title": "libpng read", "affected": [], "metrics": []}}},
    "CVE-2026-4001": {"containers": {"cna": {"title": "whisper flaw", "affected": [
        {"product": "whisper.cpp", "versions": [{"version": "< 1.9.6", "status": "affected"}]}],
        "metrics": [{"cvssV3_1": {"baseSeverity": "MEDIUM"}}]}}},
}
OSV_VULNS = {
    "CVE-2026-2001": {"id": "CVE-2026-2001", "summary": "FFmpeg overflow"},
    "CVE-2026-2002": {"id": "CVE-2026-2002"},
    "CVE-2026-2003": {"id": "CVE-2026-2003"},
    "UBUNTU-CVE-2026-3001": {"id": "UBUNTU-CVE-2026-3001", "upstream": ["CVE-2026-3001"],
                             "severity": [{"type": "Ubuntu", "score": "high"}],
                             "affected": [{"ranges": [{"type": "ECOSYSTEM", "events": [
                                 {"introduced": "0"}, {"fixed": "1.6.43-5ubuntu0.8"}]}]}]},
    "UBUNTU-CVE-2026-3002": {"id": "UBUNTU-CVE-2026-3002", "severity": [{"type": "Ubuntu", "score": "low"}]},
    # (1.0, item 173) a RustSec record rates nothing itself; the GitHub advisory it names does
    "RUSTSEC-2026-0101": {"id": "RUSTSEC-2026-0101", "summary": "ring: a flaw in a made-up function", "aliases": ["GHSA-aaaa-bbbb-cccc"],
                          "affected": [{"ranges": [{"type": "ECOSYSTEM", "events": [{"introduced": "0"}, {"fixed": "0.17.14"}]}]}]},
    "GHSA-aaaa-bbbb-cccc": {"id": "GHSA-aaaa-bbbb-cccc", "database_specific": {"severity": "HIGH"}},
    # (Android 0.109.1, item 401) a GitHub advisory for an action, as OSV gives it (ecosystem "GitHub Actions")
    "GHSA-dddd-eeee-ffff": {"id": "GHSA-dddd-eeee-ffff", "summary": "bad-action: a made-up flaw that leaks the token",
                            "database_specific": {"severity": "HIGH"},
                            "affected": [{"package": {"ecosystem": "GitHub Actions", "name": "owner/bad-action"},
                                          "ranges": [{"type": "ECOSYSTEM", "events": [{"introduced": "0"}, {"fixed": "1.2.1"}]}]}]},
}


class Net:
    def __init__(self, **over):
        self.posts = []
        self.queries = []
        self.over = over
        self.existing = over.get("existing", [])

    def git_tags(self, url):
        if url in self.over.get("git_fail", ()):
            raise sw.SourceError("git down")
        return dict(TAGS[url])

    def http(self, url, data=None, headers=None, tries=3, timeout=40):
        if data is not None:
            if url.endswith("/querybatch"):
                out = []
                for q in data["queries"]:
                    self.queries.append(q)
                    if q.get("commit") == "f902":
                        out.append({"vulns": [{"id": "CVE-2026-2001"}, {"id": "CVE-2026-2002"}, {"id": "CVE-2026-2003"}]})
                    elif q.get("commit") == "f400":
                        out.append({"vulns": [] if self.over.get("empty_canary") else [{"id": "CVE-2018-1"}]})
                    elif q.get("package", {}).get("ecosystem") == "Maven":
                        out.append({})
                    elif q.get("package", {}).get("ecosystem") == "GitHub Actions":
                        out.append({"vulns": [{"id": "GHSA-dddd-eeee-ffff"}]}
                                   if q["package"]["name"] == "owner/bad-action" and self.over.get("action_finding") else {})
                    elif q.get("package", {}).get("ecosystem") == "crates.io":
                        out.append({"vulns": [{"id": "RUSTSEC-2026-0101"}]} if q["package"]["name"] == "ring" else {})
                    elif q.get("version") == "1.6.43-5ubuntu0.7":
                        out.append({"vulns": [{"id": "UBUNTU-CVE-2026-3001"}, {"id": "UBUNTU-CVE-2026-3002"}]})
                    elif q.get("version") == "1.6.0-1":
                        out.append({"vulns": [{"id": "UBUNTU-CVE-2020-1"}]})
                    else:
                        out.append({})
                return 200, json.dumps({"results": out}).encode()
            self.posts.append((url, data))
            return (201 if "/issues" in url or "/labels" in url else 200), b"{}"
        if url.endswith("/com/microsoft/onnxruntime/onnxruntime/maven-metadata.xml"):
            if self.over.get("maven_missing"):
                return 404, b""
            return 200, b"<metadata><versioning><versions><version>1.32.0</version><version>1.33.0</version></versions></versioning></metadata>"
        if url.startswith("https://api.osv.dev/v1/vulns/"):
            v = OSV_VULNS.get(url.rsplit("/", 1)[1])
            return (200, json.dumps(v).encode()) if v else (404, b"")
        if url.startswith(sw.CVELIST):
            cve = url.rsplit("/", 1)[1][:-5]
            r = RECORDS.get(cve)
            return (200, json.dumps(r).encode()) if r else (404, b"")
        if url.startswith("https://qt.example/list"):
            text = self.over.get("qt_list", QT_LIST)
            return 200, text.encode()
        if "/security-advisories" in url:
            if "whisper.cpp" in url:
                return 200, json.dumps([{"ghsa_id": "GHSA-aaaa-bbbb-cccc", "cve_id": "CVE-2026-4001", "severity": "high",
                                         "summary": "whisper flaw", "html_url": "https://github.com/advisory",
                                         "vulnerabilities": [{"vulnerable_version_range": "< 1.9.6",
                                                              "patched_versions": "1.9.6"}]}]).encode()
            return 200, b"[]"
        if "/releases/tags/" in url:
            return 404, b""
        if url.endswith("/commits?per_page=1"):
            age = self.over.get("last_commit_days", 3)
            if age is None:
                return 404, b""
            t = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - age * 86400 - 3600))
            return 200, json.dumps([{"commit": {"committer": {"date": t}}}]).encode()
        if "/issues?labels=" in url:
            return 200, json.dumps(self.existing).encode()
        if "/comments" in url:
            return 200, b"[]"
        raise AssertionError("unexpected request " + url)


def run(dry, **over):
    net = Net(**over)
    sw.http, sw.git_tags = net.http, net.git_tags
    path = os.path.join(os.environ.get("TMPDIR", "/tmp"), "secwatch-test-list.json")
    with open(path, "w", encoding="utf-8") as fh:
        json.dump(WL, fh)
    os.environ.update(GITHUB_REPOSITORY="owner/repo", GITHUB_REPOSITORY_OWNER="owner", GH_TOKEN="t")
    os.environ.pop("GITHUB_STEP_SUMMARY", None)
    buf = io.StringIO()
    with redirect_stdout(buf):
        rc = sw.main(["--watchlist", path] + (["--dry-run"] if dry else []))
    return rc, buf.getvalue(), net


rc, out, net = run(True)
lines = re.findall(r"^  ((?:Security|Release) watch: .*)", out, re.M)
keys = sorted(k for l in lines for k in l.rsplit(": ", 1)[1].split(", "))
check("dry run: the run ends well", rc == 0, out[-600:])
check("dry run: High findings for versions we ship are reported, and only those",
      keys == ["CVE-2026-1001", "CVE-2026-2001", "CVE-2026-3001", "CVE-2026-4001", "Qt 6.12.1", "RUSTSEC-2026-0101"], keys)
check("one issue per project, named by its title",
      "  Security watch: FFmpeg: 1 finding rated High or Critical: CVE-2026-2001" in out
      and "  Release watch: Qt 6.12.1 is out: Qt 6.12.1" in out, lines)
check("a GitHub advisory rated High counts, though the CNA says Medium", "CVE-2026-4001 High" in out)
check("the release asked for is reported", "Release watch: Qt 6.12.1 is out" in out)
check("dry run: no issue written", not net.posts and "(dry run: no issue written)" in out, net.posts)
check("the report names every part", all(p in out for p in ("Qt 6.12.0:", "FFmpeg 9.0.2:", "whisper.cpp 1.9.5:",
                                                             "Ubuntu packages in the AppImage")))
check("a part pinned by a commit: OSV is asked for that commit, its repository's tags are not read, no newer release",
      {"commit": "b93885dcb70aae50c6f76b0fe4e0868f029a077e"} in net.queries
      and "Sonic b93885dcb70aae50c6f76b0fe4e0868f029a077e: newer releases none; OSV 0" in out, out[-900:])
check("a part from Maven Central: OSV is asked for the Maven package and version, no repository is read, the newer release is named",
      {"package": {"name": "com.microsoft.onnxruntime:onnxruntime", "ecosystem": "Maven"}, "version": "1.32.0"} in net.queries
      and "ONNX Runtime 1.32.0: newer releases 1.33.0" in out, out[-500:])
check("libqbwan's crates: OSV is asked for each at its version (crates.io); RustSec's finding is rated by its GitHub advisory",
      {"package": {"name": "ring", "ecosystem": "crates.io"}, "version": "0.17.13"} in net.queries
      and {"package": {"name": "tokio", "ecosystem": "crates.io"}, "version": "1.50.0"} in net.queries
      and "Rust crates in libqbwan (crates.io): 2 asked, 1 known vulnerabilities, 1 rated High or Critical" in out
      and "RUSTSEC-2026-0101" in keys, out[-900:])
# (Android 0.109.1, item 401) the GitHub actions the workflows use: OSV is asked for each at its version (GitHub's advisory database)
check("the workflows' GitHub actions: OSV is asked for each at its version (ecosystem GitHub Actions), with a line in the report",
      {"package": {"name": "actions/checkout", "ecosystem": "GitHub Actions"}, "version": "5.1.0"} in net.queries
      and {"package": {"name": "owner/bad-action", "ecosystem": "GitHub Actions"}, "version": "1.2.0"} in net.queries
      and "GitHub actions of the workflows (GitHub Actions): 2 asked, 0 known vulnerabilities, 0 rated High or Critical" in out,
      out[-900:])
rc, out, net = run(True, action_finding=True)
lines = re.findall(r"^  ((?:Security|Release) watch: .*)", out, re.M)
check("an action with a GitHub advisory rated High is reported, with the action in the report's line",
      rc == 0 and "GitHub actions of the workflows (GitHub Actions): 2 asked, 1 known vulnerabilities, 1 rated High or Critical" in out
      and any("GHSA-dddd-eeee-ffff" in l for l in lines), out[-900:])
rc, out, net = run(False, action_finding=True)
body = next((d["body"] for u, d in net.posts if u.endswith("/issues") and "GHSA-dddd-eeee-ffff" in d["body"]), "")
check("an action's issue names the action, the advisory's rating and the fixed version",
      all(x in body for x in ("owner/bad-action 1.2.0 (a GitHub action of the workflows)", "GHSA: high (advisory)", "1.2.1",
                              "security-watch-group: action: owner/bad-action")), body)
rc, out, net = run(True)
# (Android 0.109.0, item 369 stage 3b) the Android line's list names no Ubuntu package: the run asks OSV for none and says
# nothing about them
_saved = json.loads(json.dumps(WL))
WL.pop("ubuntu")
WL["osv_canaries"] = [c for c in WL["osv_canaries"] if (c.get("package") or {}).get("ecosystem") != "Ubuntu:24.04:LTS"]
rc, out, net = run(True)
WL.clear()
WL.update(_saved)
check("a list without Ubuntu packages: the run ends well, asks OSV for no Ubuntu package and reports none",
      rc == 0 and "Ubuntu packages" not in out and "CVE-2026-3001" not in out
      and not any(str((q.get("package") or {}).get("ecosystem", "")).startswith("Ubuntu") for q in net.queries)
      and "FFmpeg 9.0.2:" in out, out[-900:])
rc, out, net = run(True, maven_missing=True)
check("Maven Central's metadata that cannot be read fails the run", rc == 1 and "Maven Central's metadata" in out, out[-300:])
rc, out, net = run(True)
check("the report names newer releases", "newer releases 6.12.1" in out and "newer releases 1.9.6" in out)

rc, out, net = run(False, existing=[
    {"number": 3, "state": "closed", "comments": 0, "body": "<!-- security-watch-key: CVE-2026-2001 -->\n"
     "<!-- security-watch-group: https://github.com/FFmpeg/FFmpeg -->"},
    {"number": 7, "state": "open", "comments": 1, "body": "<!-- security-watch-group: https://github.com/ggml-org/whisper.cpp -->"}])
issues = [d for u, d in net.posts if u.endswith("/issues")]
comments = [(u, d) for u, d in net.posts if u.endswith("/comments")]
check("a real run writes issues for new findings only", rc == 0 and len(issues) == 4
      and not any("FFmpeg" in d["title"] for d in issues), [d["title"] for d in issues])
check("a new finding for a project with an open issue becomes a comment on it", len(comments) == 1
      and comments[0][0].endswith("/issues/7/comments") and "CVE-2026-4001" in comments[0][1]["body"]
      and not any("whisper" in d["title"] for d in issues), comments)
check("issues carry the label and are assigned to the owner",
      all(d["labels"] == ["security"] and d["assignees"] == ["owner"] for d in issues))
body = next((d["body"] for d in issues if "CVE-2026-3001" in d["body"]), "")
check("an issue says what, where, how rated and how found",
      all(s in body for s in ("**What:** libpng read", "libpng1.6 1.6.43-5ubuntu0.7", "Ubuntu: high (priority)",
                              "1.6.43-5ubuntu0.8", "OSV.dev", "security-watch-key: CVE-2026-3001",
                              "security-watch-group: ubuntu: libpng1.6")), body)
check("the label is made before the first issue", net.posts and net.posts[0][0].endswith("/labels"))
body = next((d["body"] for d in issues if "RUSTSEC-2026-0101" in d["body"]), "")
check("a crate's issue names the crate and the library, the GitHub advisory's rating and the fixed version",
      all(x in body for x in ("ring 0.17.13 (Rust crate in libqbwan)", "GitHub advisory: high (advisory)", "0.17.14",
                              "security-watch-group: crate: ring")), body)

rc, out, net = run(False, empty_canary=True)
check("a source that answers nothing where it must fails the run", rc == 1 and "SOURCE FAILED" in out and not net.posts)
rc, out, net = run(True, git_fail=("https://github.com/ggml-org/whisper.cpp",))
check("a repository that cannot be read fails the run", rc == 1 and "git down" in out)
rc, out, net = run(True, qt_list="nothing here")
check("Qt's list in another form fails the run", rc == 1 and "Qt's list" in out)
saved = TAGS["https://github.com/FFmpeg/FFmpeg"].pop("n9.0.2")
rc, out, net = run(True)
TAGS["https://github.com/FFmpeg/FFmpeg"]["n9.0.2"] = saved
check("a version whose tag is not there fails the run", rc == 1 and "n9.0.2" in out)

# ---------------------------------------------------------------------------------------------------- the real list
with open(os.path.join(ROOT, "tools", "security-watch.json"), encoding="utf-8") as fh:
    real = json.load(fh)
# (Android 0.109.0) the license list of what the APK ships; the AppImage's list is the Linux line's
with open(os.path.join(ROOT, "resources", "licenses-android", "index.json"), encoding="utf-8") as fh:
    lic = {c["name"]: c for c in json.load(fh)["components"]}


def pinned(pin):
    if "licenses" in pin:
        return (lic.get(pin["licenses"]) or {}).get("version")
    if "comes_with" in pin:
        return None
    with open(os.path.join(ROOT, pin["file"]), encoding="utf-8") as fh:
        m = re.search(pin["pattern"], fh.read())
    return m.group(1) if m else None


bad = []
for c in [real["qt"]] + real["components"]:
    if not all(c.get(k) for k in ("name", "version", "repo", "tag", "uses", "pin")) or "{v}" not in c["tag"]:
        bad.append(c.get("name"))
        continue
    pin = c["pin"]
    if "comes_with" in pin:
        # "Qt <version>" or "<name of another part> <version>": the part's version is the one of the part it comes with
        owners = {"Qt": real["qt"]["version"]}
        owners.update({x["name"]: x["version"] for x in real["components"]})
        name, _, ver = pin["comes_with"].rpartition(" ")
        if owners.get(name) != ver:
            bad.append(f"{c['name']}: comes with {pin['comes_with']}, the list has {name} {owners.get(name)}")
    elif pinned(pin) != c["version"]:
        bad.append(f"{c['name']}: list {c['version']}, build {pinned(pin)}")
check("every part of the watch list has the version the build uses", not bad, bad)
check("the list names no Ubuntu package and no zlib inside Qt: the APK carries none (Android's own libz is used)",
      "ubuntu" not in real and not any(c.get("package") for c in lic.values())
      and not any(c["name"] == "zlib" or c.get("pin", {}).get("licenses") == "Data Compression Library (zlib) (in Qt)"
                  for c in real["components"])
      and not any((q.get("package") or {}).get("ecosystem", "").startswith("Ubuntu") for q in real.get("osv_canaries", [])),
      [c["name"] for c in real["components"]])
check("the Linux line's license list is not in this source (the APK takes resources/licenses-android)",
      not os.path.exists(os.path.join(ROOT, "resources", "licenses")))

# (Android 0.109.0, item 370) packaging/android/collect-licenses-android.py keeps the APK's list with the list itself as its
# base (it read the Windows list, which left with stage 2 of item 369, and stopped): run on a copy, with stand-in texts for
# the parts it makes, it keeps every other entry and text as they stand and gives the same entries in the same order
import shutil
import subprocess
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    lst = os.path.join(tmp, "list")
    shutil.copytree(os.path.join(ROOT, "resources", "licenses-android"), lst)
    extra = os.path.join(tmp, "extra")
    by_text = {c["text"]: c for c in json.load(open(os.path.join(lst, "index.json"), encoding="utf-8"))["components"]}

    def put(rel, body):
        os.makedirs(os.path.dirname(os.path.join(extra, rel)), exist_ok=True)
        with open(os.path.join(extra, rel), "w", encoding="utf-8") as fh:
            fh.write(body)
    for pid, lic_file in (("forkfd", "LICENSE"), ("libtiff", "COPYRIGHT")):
        name = by_text[f"qt-{pid}.txt"]["name"].replace(" (in Qt)", "")
        put(f"{pid}/qt_attribution.json", json.dumps({"Name": name, "Version": "1", "Copyright": "(c) them", "License": "MIT"}))
        put(f"{pid}/{lic_file}", "license text")
    for pid in ("dr_libs", "resonance-audio", "pffft", "eigen", "signalsmith-stretch"):
        name = by_text[f"qt-{pid}.txt"]["name"].replace(" (in Qt Multimedia)", "")
        put(f"{pid}/qt_attribution.json", json.dumps({"Name": name, "License": "MIT", "LicenseFile": "LICENSE",
                                                       "Copyright": "(c) them"}))
        put(f"{pid}/LICENSE", "license text")
    for rel in ("ffmpeg/LICENSE.md", "ffmpeg/COPYING.LGPLv2.1", "openssl/LICENSE.txt", "libcxx/LICENSE.TXT"):
        put(rel, "license text")
    p = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "packaging", "android", "collect-licenses-android.py"),
                        extra, lst], capture_output=True, text=True)
    before = json.load(open(os.path.join(ROOT, "resources", "licenses-android", "index.json"), encoding="utf-8"))
    after = json.load(open(os.path.join(lst, "index.json"), encoding="utf-8")) if p.returncode == 0 else {"components": []}
    made = ("qt-forkfd.txt", "qt-libtiff.txt", "qt-dr_libs.txt", "qt-resonance-audio.txt", "qt-pffft.txt", "qt-eigen.txt",
            "qt-signalsmith-stretch.txt", "ffmpeg.txt", "openssl.txt", "libcxx.txt", "androidx.txt", "kotlin.txt",
            "guava-jspecify.txt")
    kept = [c for c in before["components"] if c["text"] not in made]

    def same_text(name):
        with open(os.path.join(ROOT, "resources", "licenses-android", "texts", name), encoding="utf-8") as a, \
                open(os.path.join(lst, "texts", name), encoding="utf-8") as b:
            return a.read() == b.read()
    check("the license script runs without the Windows list and keeps the APK's list as its base",
          p.returncode == 0 and not os.path.exists(os.path.join(ROOT, "resources", "licenses-windows")),
          (p.stdout + p.stderr)[-400:])
    check("it gives the same entries in the same order, keeps every entry it does not make as it stands, text and all",
          [c["name"] for c in after["components"]] == [c["name"] for c in before["components"]]
          and [c for c in after["components"] if c["text"] not in made] == kept
          and after.get("commonLicenses") == before["commonLicenses"]
          and all(same_text(c["text"]) for c in kept + before["commonLicenses"]),
          [c["name"] for c in after["components"]][:5])
    # an entry that names another system's place is refused
    shutil.rmtree(lst)
    shutil.copytree(os.path.join(ROOT, "resources", "licenses-android"), lst)
    idx = json.load(open(os.path.join(lst, "index.json"), encoding="utf-8"))
    idx["components"][2]["where"] = "Qt6Core.dll"
    json.dump(idx, open(os.path.join(lst, "index.json"), "w", encoding="utf-8"))
    p = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "packaging", "android", "collect-licenses-android.py"),
                        extra, lst], capture_output=True, text=True)
    check("an entry that names a place of another system (a .dll) stops the script", p.returncode != 0
          and "another system" in p.stderr, p.stderr[-300:])
check("the release asked for is newer than the Qt we ship",
      all(sw.vcmp(sw.vtuple(v), sw.vtuple(real["qt"]["version"])) > 0 for v in real["qt"].get("tell_when_released", [])))

# 1.0 (item 173): libqbwan's crates, made from the lock file (tools/security-watch.py --crates engines/qbwan)
import hashlib
with open(os.path.join(ROOT, "engines", "qbwan", "Cargo.lock"), "rb") as fh:
    lock_raw = fh.read()
crates = real.get("crates") or {}
check("the watch list's crates were made from the lock file as it is (a changed Cargo.lock needs a new list: "
      "tools/security-watch.py --crates engines/qbwan)", crates.get("lock_sha256") == hashlib.sha256(lock_raw).hexdigest(),
      crates.get("lock_sha256"))
in_lock = sw.lock_versions(lock_raw.decode("utf-8"))
missing = [k for k, v in (crates.get("packages") or {}).items() if (k.split(" ")[0], v) not in in_lock]
check("every crate of the list is in Cargo.lock at that version", crates.get("ecosystem") == "crates.io" and not missing, missing)
check("the list holds the library's main crates and about 300 in all (not the test relay's server)",
      all(k in crates.get("packages", {}) for k in ("iroh", "iroh-relay", "rustls", "ring", "tokio"))
      and 200 <= len(crates.get("packages", {})) <= 450 and "rcgen" not in crates.get("packages", {}),
      len(crates.get("packages", {})))
# 0.102.0 (item 199): libqbvoice's crates
with open(os.path.join(ROOT, "engines", "qbvoice", "Cargo.lock"), "rb") as fh:
    voice_raw = fh.read()
voice = real.get("crates_qbvoice") or {}
check("libqbvoice's crates were made from its lock file as it is (tools/security-watch.py --crates engines/qbvoice)",
      voice.get("lock_sha256") == hashlib.sha256(voice_raw).hexdigest(), voice.get("lock_sha256"))
voice_lock = sw.lock_versions(voice_raw.decode("utf-8"))
missing = [k for k, v in (voice.get("packages") or {}).items() if (k.split(" ")[0], v) not in voice_lock]
check("every crate of that list is in its Cargo.lock at that version, the library's main crates among them",
      not missing and all(k in voice.get("packages", {}) for k in ("ptts", "xn", "tokenizers", "rayon")), missing)
check("a canary for crates.io (a crate version with a known advisory)",
      {"package": {"name": "smallvec", "ecosystem": "crates.io"}, "version": "1.6.0"} in real.get("osv_canaries", []))
# (Android 0.109.1, item 401) the list's actions are those the workflows use, at the versions their pinned commits name
wf_uses, unpinned = {}, []
wf_dir = os.path.join(ROOT, ".github", "workflows")
for fn in sorted(os.listdir(wf_dir)):
    if not fn.endswith((".yml", ".yaml")):
        continue
    with open(os.path.join(wf_dir, fn), encoding="utf-8") as fh:
        for ln in fh:
            m = re.match(r"\s*(?:-\s+)?uses:\s*(\S+)(.*)$", ln)
            if not m or m.group(1).startswith("./"):
                continue
            u = re.fullmatch(r"([\w.-]+/[\w.-]+)(?:/[\w./-]+)?@([0-9a-f]{40})", m.group(1))
            v = re.match(r"\s*#\s*v?(\d+(?:\.\d+)*)(?![\d.])", m.group(2))
            if not u or not v:
                unpinned.append(f"{fn}: {ln.strip()}")
                continue
            wf_uses.setdefault(u.group(1), set()).add((u.group(2), v.group(1)))
check("every action of the workflows is pinned to a commit and names its version ('uses: owner/name@<commit> # v<version>')",
      not unpinned and wf_uses, unpinned)
two = {k: sorted(v) for k, v in wf_uses.items() if len(v) > 1}
check("each action is used at one commit and version in all workflows", not two, two)
acts = real.get("actions") or {}
listed = acts.get("packages") or {}
used = {k: next(iter(v))[1] for k, v in wf_uses.items()}
check("the watch list's GitHub actions are the workflows' actions at their versions (tools/security-watch.json \"actions\")",
      acts.get("ecosystem") == "GitHub Actions" and listed == used,
      {"only in the list": sorted(set(listed.items()) - set(used.items())),
       "only in the workflows": sorted(set(used.items()) - set(listed.items()))})
check("a canary for GitHub Actions (an action version with a known advisory)",
      any((c.get("package") or {}).get("ecosystem") == "GitHub Actions" and c.get("version")
          for c in real.get("osv_canaries", [])), real.get("osv_canaries"))
names = [c["name"] for c in real["components"]]
check("the parts inside Qt's own build are in the list with the versions of Qt 6.12.1's own files",
      {c["name"]: c["version"] for c in real["components"]}.items() >= {
          "HarfBuzz (in Qt)": "15.1.0", "PCRE2 (in Qt)": "10.49", "libpng (in Qt)": "1.6.59",
          "libjpeg-turbo (in Qt)": "3.2.1", "FreeType (in Qt)": "2.15.0", "MD4C (in Qt)": "0.6.0", "FFmpeg": "9.1"}.items()
      and real["qt"]["version"] == "6.12.1", [(c["name"], c["version"]) for c in real["components"]])
byname = {c["name"]: c for c in real["components"]}
# (Android 0.109.0: the AppImage runtime and oneDNN are the Linux line's; they left this list with the Linux parts)
check("PDFium is watched, with its note on what the databases know; no AppImage runtime",
      "PDFium (in Qt PDF)" in byname and byname["PDFium (in Qt PDF)"].get("note")
      and byname["PDFium (in Qt PDF)"]["version"] == "140.0.7339.264"
      and "AppImage runtime (type2-runtime)" not in byname and "oneDNN" not in byname
      and "1afaa1a380fcd06cec420f3e5b6ec1d2ccb920dc" in byname["PDFium (in Qt PDF)"]["note"], list(byname))
check("a part that no database names is not asked from OSV", byname["PDFium (in Qt PDF)"].get("osv") is False)
# (Android 0.109.0, item 370) the list names what the APK carries: Speech Transcription uses the AI engine's whisper.cpp 1.9.6
# (whisper.cpp 1.9.5 of tools/get-whisper.sh is only the models workflow's command line on the build machine, and its ggml
# copy with it), and libqbvoice took the place of Kokoro and espeak-ng (Android 0.106.0, item 199); no part's use or note
# names another system's build, and Qt's modules are the APK's (no Wayland)
check("the list watches only what the APK carries: no whisper.cpp 1.9.5 or its ggml copy, no espeak-ng; the AI engine's parts are",
      not {"whisper.cpp", "ggml (in whisper.cpp)", "espeak-ng"} & set(byname)
      and all(n in byname for n in ("ggml (AI engine)", "whisper.cpp (AI engine)", "qwentts.cpp", "Sonic", "ONNX Runtime",
                                    "FFmpeg", "Qt PDF", "Hunspell", "OpenSSL")), list(byname))
others = [c["name"] for c in [real["qt"]] + real["components"]
          if re.search(r"Linux|Windows|AppImage|Ubuntu|\.exe|\.dll", c.get("uses", "") + " " + c.get("note", ""))]
others += [h["key"] for h in real.get("handled", []) if re.search(r"Linux|Windows|win-crypto", h["reason"])]
others += ["crates"] if re.search(r"Linux|Windows", real["crates"]["comment"]) else []
check("no part's use or note, no handled finding names the build of another system", not others, others)
check("Qt's modules are the APK's: no Wayland", "qtwayland" not in real["qt"]["modules"]
      and {"qtbase", "qtpdf", "qtmultimedia"} <= set(real["qt"]["modules"]), real["qt"]["modules"])

# ---------------------------------------------------------------------------------------------------- the quiet repository
rc, out, net = run(True, last_commit_days=3)
check("a repository with a recent commit gets no line about quiet", rc == 0 and "QUIET REPOSITORY" not in out, out[-300:])
rc, out, net = run(True, last_commit_days=49)
check("49 days without a commit: no line yet", rc == 0 and "QUIET REPOSITORY" not in out)
rc, out, net = run(True, last_commit_days=50)
check("50 days without a commit: a line in the report, and the run goes on",
      rc == 0 and "QUIET REPOSITORY: no commit for 50 days" in out and "60 days" in out and "Findings rated High or Critical" in out, out[-400:])
rc, out, net = run(True, last_commit_days=None)
check("a last commit that cannot be read is a warning, not a failure", rc == 0 and "warning: the last commit of owner/repo" in out, out[-300:])

# ---------------------------------------------------------------------------------------------------- the workflow
with open(os.path.join(ROOT, ".github", "workflows", "security-watch.yml"), encoding="utf-8") as fh:
    wf = fh.read()
# (Android 0.109.0: in the Android line nothing starts by itself (the user, 2026-12-17), and GitHub starts a schedule only from
# the default branch, which is the Linux line's: the Android line's workflow starts by hand only)
on_part = wf.split("\non:", 1)[1].split("\npermissions:", 1)[0] if "\non:" in wf else ""
check("the workflow starts by hand only (the Android line: nothing runs by itself)",
      "workflow_dispatch:" in on_part and not re.search(r"^\s*(schedule|push|pull_request):", on_part, re.M), on_part)
check("the workflow may read the code and its own runs and write issues, nothing else",
      re.search(r"^permissions:\n  contents: read\n  issues: write\n  actions: read\n(?!  )", wf, re.M) is not None)
check("the workflow checks out only the watch's two files",
      re.search(r"sparse-checkout: \|\n\s+tools/security-watch\.py\n\s+tools/security-watch\.json\n", wf) is not None
      and "sparse-checkout-cone-mode: false" in wf and "persist-credentials: false" in wf)
check("a push to the work branch is a dry run", "all/security-watch" in wf
      and "github.event_name == 'push' && '--dry-run'" in wf)

# ---------------------------------------------------------------------------------------------------- FFmpeg's source
# 0.93.0: tools/verify-ffmpeg-source.sh accepts an archive only with a good signature of the key with the expected
# fingerprint (here a key made for the check; the real one is named in tools/get-ffmpeg.sh)
import shutil
import subprocess
import tempfile

verify = os.path.join(ROOT, "tools", "verify-ffmpeg-source.sh")
with open(os.path.join(ROOT, "tools", "get-ffmpeg.sh"), encoding="utf-8") as fh:
    getff = fh.read()
fpr_real = re.search(r"^KEY_FPR=([0-9A-F]{40})$", getff, re.M)
check("get-ffmpeg.sh names FFmpeg 9.1 from ffmpeg.org, its signature file, the key file and the key's fingerprint",
      re.search(r"^VERSION=9\.1$", getff, re.M) and "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz" in getff
      and "SIG_URL=$URL.asc" in getff and "https://ffmpeg.org/ffmpeg-devel.asc" in getff and fpr_real is not None
      and "--enable-gpl" not in getff)
bf = open(os.path.join(ROOT, "tools", "build-ffmpeg.sh"), encoding="utf-8").read()
check("the FFmpeg build has no GPL or non-free switch", "--enable-gpl" not in bf and "--enable-nonfree" not in bf
      and "--enable-version3" not in bf)
if shutil.which("gpg") and shutil.which("gpgv"):
    work = tempfile.mkdtemp(prefix="qb-verify-")
    home = os.path.join(work, "home")
    os.makedirs(home, mode=0o700)
    env = dict(os.environ, GNUPGHOME=home)
    gen = lambda who: subprocess.run(["gpg", "--batch", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-generate-key",
                                      who, "ed25519", "sign", "never"], env=env, capture_output=True, text=True)
    fprs = {}
    for who in ("Release Key <release@example.org>", "Other Key <other@example.org>"):
        gen(who)
        out = subprocess.run(["gpg", "--batch", "--with-colons", "--fingerprint", who], env=env, capture_output=True, text=True).stdout
        fprs[who.split()[0]] = [l.split(":")[9] for l in out.splitlines() if l.startswith("fpr")][0]
    tar = os.path.join(work, "ffmpeg-9.1.tar.xz")
    with open(tar, "wb") as fh:
        fh.write(b"not really FFmpeg\n")
    asc = tar + ".asc"
    subprocess.run(["gpg", "--batch", "--pinentry-mode", "loopback", "--passphrase", "", "--local-user", fprs["Release"],
                    "--armor", "--detach-sign", "--output", asc, tar], env=env, check=True, capture_output=True)
    keys = os.path.join(work, "keys.asc")
    with open(keys, "wb") as fh:
        for who in ("Release", "Other"):
            fh.write(subprocess.run(["gpg", "--batch", "--armor", "--export", fprs[who]], env=env, capture_output=True).stdout)
    envv = dict(os.environ)
    envv.pop("GNUPGHOME", None)
    ver = lambda t, a, k, f: subprocess.run([verify, t, a, k, f], env=envv, capture_output=True, text=True)
    r = ver(tar, asc, keys, fprs["Release"])
    sha = subprocess.run(["sha256sum", tar], capture_output=True, text=True).stdout.split()[0]
    check("a good signature of the expected key: accepted, with the SHA-256 and the line to pin",
          r.returncode == 0 and f'pin this: SHA256="{sha}"' in r.stdout, r.stdout + r.stderr)
    r = ver(tar, asc, keys, fprs["Other"])
    check("a good signature of another key than the expected one is refused", r.returncode == 1 and "STOP" in r.stderr, r.stderr)
    r = ver(tar, asc, keys, "FCF986EA15E6E293A5644F10B4322F04D67658D8")
    check("a key file without the expected fingerprint stops with the fingerprints it holds",
          r.returncode == 1 and "STOP" in r.stderr and fprs["Release"] in r.stderr and fprs["Other"] in r.stderr, r.stderr)
    with open(tar, "ab") as fh:
        fh.write(b"changed\n")
    r = ver(tar, asc, keys, fprs["Release"])
    check("an archive that was changed after signing is refused", r.returncode == 1 and "pin this" not in r.stdout, r.stdout + r.stderr)
    shutil.rmtree(work, ignore_errors=True)
else:
    print("(no gpg: the signature checks are left out)")

# ---------------------------------------------------------------------------------------------------- 0.108.0 (item 359)
# a fresh copy of the module: the runs above replaced its network
spec2 = importlib.util.spec_from_file_location("secwatch2", os.path.join(ROOT, "tools", "security-watch.py"))
sw2 = importlib.util.module_from_spec(spec2)
spec2.loader.exec_module(sw2)
check("Retry-After in seconds, as an HTTP date, missing, and too long",
      sw2.retry_after("120") == 120 and sw2.retry_after(None) == 60 and sw2.retry_after("99999") == sw2.WAIT_CAP
      and 20 <= sw2.retry_after(time.strftime("%a, %d %b %Y %H:%M:%S GMT", time.gmtime(time.time() + 30))) <= 31)
import urllib.error
import urllib.request
waits, answers = [], []


class _Resp:
    status = 200

    def read(self):
        return b"ok"

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False


def _urlopen(req, timeout=40):
    if answers:
        code, ra = answers.pop(0)
        raise urllib.error.HTTPError(req.full_url, code, "x", {"Retry-After": ra} if ra else {}, io.BytesIO(b""))
    return _Resp()


saved_open = urllib.request.urlopen
urllib.request.urlopen, sw2.SLEEP = _urlopen, waits.append
answers[:] = [(429, "7"), (429, "8")]
st, body = sw2.http("https://repo1.example/maven-metadata.xml")
check("HTTP 429: the watch waits as long as the server asks and then reads the answer",
      st == 200 and body == b"ok" and waits == [7, 8], waits)
waits.clear()
answers[:] = [(429, "5")] * 4 + [(503, None)] * 3
try:
    sw2.http("https://repo1.example/maven-metadata.xml")
    failed = False
except sw2.SourceError:
    failed = True
check("HTTP 429 is waited out at most three times; other errors keep their three tries", failed and waits[:3] == [5, 5, 5]
      and len(waits) == 5, waits)
urllib.request.urlopen = saved_open

check("a part's line: only newer releases of that line (OpenSSL 3.5 beside its 4.x line)",
      sw.newer_versions({"version": "3.5.9", "tag": "openssl-{v}", "line": "3.5"},
                        {"openssl-3.5.10": "", "openssl-4.0.1": "", "openssl-3.6.0": ""}) == ["3.5.10"])

WL["components"].append({"name": "PDFium (in Qt PDF)", "version": "140.0.7339.264", "repo": "https://github.com/chromium/chromium",
                         "tag": "{v}", "osv": False, "newer": False, "uses": "PDF files"})
rc, out, net = run(True, git_fail=("https://github.com/ggml-org/whisper.cpp", "https://github.com/chromium/chromium"))
check("a part whose source cannot be read is not checked; the other parts still are, and the run fails at its end",
      rc == 1 and "NOT CHECKED: whisper.cpp 1.9.5: git down" in out and "FFmpeg 9.0.2:" in out
      and "Ubuntu packages in the AppImage" in out and "CVE-2026-2001" in out
      and "NOT CHECKED: 1 part(s) or source(s)" in out, out[-900:])
check("a part whose newer releases are not followed: its repository's tags are not read",
      "PDFium (in Qt PDF) 140.0.7339.264: newer releases none" in out and "chromium" not in out.split("NOT CHECKED: 1")[1], out[-600:])
rc, out, net = run(False, git_fail=("https://github.com/ggml-org/whisper.cpp",))
check("a real run with a part not checked still writes the issues of the others, then fails",
      rc == 1 and [d for u, d in net.posts if u.endswith("/issues")], [u for u, d in net.posts])
WL["handled"] = [{"key": "CVE-2026-2001", "part": "FFmpeg 9.0.2", "reason": "patched in our own build"}]
rc, out, net = run(True)
lines = re.findall(r"^  ((?:Security|Release) watch: .*)", out, re.M)
check("a finding the list names as handled: shown apart with its reason, no issue",
      rc == 0 and "Handled (rated High or Critical" in out and "CVE-2026-2001 (FFmpeg 9.0.2): patched in our own build" in out
      and not any("CVE-2026-2001" in l for l in lines), lines)
del WL["handled"]
WL["components"].pop()

w = sw2.Watch({"qt": WL["qt"], "components": []})
pc = {"name": "PCRE2 (in Qt)", "version": "10.49", "repo": "https://github.com/PCRE2Project/pcre2", "tag": "pcre2-{v}",
      "security_notes": "https://notes.example/SECURITY.md", "uses": "regular expressions"}
part = w.part(pc)
w.add("GHSA-46fg-xrp3-pq67", part, pc["repo"], "the security advisories", [("x", "HIGH", "GitHub advisory", "maker")], "yes")
w.add("CVE-2026-9999", part, pc["repo"], "OSV.dev", [], "yes", links=["https://github.com/PCRE2Project/pcre2/security/advisories/GHSA-x6q9-rrjj-fq64"])
w.add("GHSA-none-none-none", part, pc["repo"], "the security advisories", [], "yes")
NOTES = ("* GHSA-v3wh-xwxv-7vgr (December 2026). Affects 10.45-10.49, and is fixed in\n  10.50.\n"
         "* GHSA-x6q9-rrjj-fq64 (December 2026). Affects 10.35-10.49, and is fixed in\n  10.50.\n"
         "* GHSA-46fg-xrp3-pq67 (December 2026). Affects 10.49 and earlier, and is fixed\n  in 10.50.\n"
         "* GHSA-rfj8-xwmg-p66r (October 2026). Affects 10.44-10.46, and is fixed in 10.47\n")
sw2.http = lambda url, *a, **k: (200, NOTES.encode())
w.fixed_from_notes(pc)
check("'Fixed in' from the part's security notes, by its key or by the advisory a link names; nothing where they do not name it",
      w.findings["GHSA-46fg-xrp3-pq67"]["fixed"] == ["10.50"] and w.findings["CVE-2026-9999"]["fixed"] == ["10.50"]
      and not w.findings["GHSA-none-none-none"]["fixed"]
      and "the part's security notes" in w.findings["GHSA-46fg-xrp3-pq67"]["how"], w.findings)

hd = {h["key"]: h for h in real.get("handled", [])}
check("the real list: RNP's two CVEs and PCRE2's two JIT advisories are handled, each with its reason",
      all(k in hd and hd[k].get("reason") for k in ("CVE-2026-144690", "CVE-2026-144689", "GHSA-46fg-xrp3-pq67",
                                                        "GHSA-xp6h-2mfg-88g9")), list(hd))
# 0.111.0: nine findings of llama.cpp that were fixed before the version here (the watch listed them again every day)
llama = {k for k, h in hd.items() if h.get("part", "").startswith("llama.cpp ") and h.get("reason")}
check("the real list: llama.cpp's nine old findings are handled, each with its reason",
      llama >= {"CVE-2026-27940", "CVE-2026-34159", "CVE-2026-33298", "CVE-2026-21869", "CVE-2025-53630", "CVE-2025-52566",
                "CVE-2025-49847", "CVE-2024-42479", "CVE-2024-32878"}, llama)
check("the real list: OpenSSL follows its 3.5 line, PDFium follows no Chromium tags, PCRE2 names its security notes",
      byname["OpenSSL"].get("line") == "3.5" and byname["PDFium (in Qt PDF)"].get("newer") is False
      and byname["PCRE2 (in Qt)"].get("security_notes", "").endswith("SECURITY.md"))
check("the real list: RNP's note names the Android build's patch, ONNX Runtime's use names the handwriting engine",
      "the Android build carries the fix of CVE-2026-144690" in byname["RNP"]["note"]
      and "handwriting engine" in byname["ONNX Runtime"]["uses"])
with open(os.path.join(ROOT, ".github", "workflows", "security-watch.yml"), encoding="utf-8") as fh:
    wf = fh.read()
check("a second start on the same day does nothing once the day's run succeeded (the Android line starts it by hand only)",
      "- cron: '" not in wf and "already succeeded today" in wf and "steps.today.outputs.done" in wf, wf[:600])

# 0.108.0 (item 358): the JIT of regular expressions is off in the program (PCRE2 10.49's JIT flaws, issue #59)
with open(os.path.join(ROOT, "src", "main.cpp"), encoding="utf-8") as fh:
    main_cpp = fh.read()
body = main_cpp.split("int main(int argc, char **argv)\n{", 1)[1]
first = [l.strip() for l in body.splitlines() if l.strip() and not l.strip().startswith("//")][0]
check("main() switches the JIT of regular expressions off as its very first statement",
      first == 'qputenv("QT_ENABLE_REGEXP_JIT", "0");', first)
check("the program's self-test fails when the JIT is on",
      'qgetenv("QT_ENABLE_REGEXP_JIT") != "0"' in main_cpp and "the JIT of regular expressions is on" in main_cpp)

print(f"{FAILS} failure(s)")
sys.exit(1 if FAILS else 0)
