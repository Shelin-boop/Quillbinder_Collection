"""Offline Windows freeze checks. Production publication needs its own review."""
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
REPO = "Shelin-boop/Quillbinder_Collection"
# The Windows line builds in the collection since 2026-12-21 (branch windows/main).
HOME = "Shelin-boop/Quillbinder_Collection"
DEV = ".github/workflows/windows-dev.yml"


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


INSTALLER_URL = "https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/v0.116.0-windows-beta/Quillbinder-0.116.0-Windows.exe"


class Preview(unittest.TestCase):
    def test_readme(self):
        text = read("README.md")
        self.assertIn("## Download for Windows", text[:1500])
        self.assertIn(INSTALLER_URL, text[:1500])
        self.assertIn(f"https://github.com/{REPO}/releases)", text[:1500])
        self.assertEqual(text.count("/releases/download/"), 1)
        for file in ("README.md", "THIRD-PARTY.md"):
            self.assertIn("releases/tag/third-party-sources", read(file))
            self.assertIn("Windows", read(file))

    def test_nas_texts(self):
        # 0.116.0: 0.114 and 0.115 handed out the text for the Docker app of a NAS with the server of 0.113
        version = runpy.run_path(str(ROOT / "tools/update-feed.py"))["cmake_var"]("APP_VERSION_WINDOWS")
        for name in ("compose.yaml", "compose-de.yaml"):
            asked = re.findall(r"(?m)^\s*image:\s*ghcr\.io/shelin-boop/quillbinder-server:(\S+)", read(ROOT / "nas-server" / name))
            self.assertEqual(asked, [version.rsplit(".", 1)[0]], name)

    def test_pages(self):
        for lang, path, other, link in (("en", "docs/index.html", "de", "de/"),
                                        ("de", "docs/de/index.html", "en", "../")):
            with self.subTest(lang=lang):
                page = read(path)
                self.assertIn(f'<html lang="{lang}"', page)
                self.assertIn(f'href="{link}" hreflang="{other}"', page)
                self.assertIn("Windows 11", page)
                self.assertEqual(page.count('class="download-button"'), 1)
                self.assertIn(f'<a class="download-button" href="{INSTALLER_URL}">', page)
                self.assertIn(INSTALLER_URL.rsplit("/", 1)[0] + "/full-setup.sha256", page)
                self.assertEqual(page.count("/releases/download/"), 2)
                self.assertNotRegex(page.replace(INSTALLER_URL, ""), r"(?i)<script|/releases/latest|href\s*=\s*[^>]*\.(exe|zip|apk|appimage|qbpkg)")
                manual = "docs/manual.md" if lang == "en" else "docs/i18n/de/manual.md"
                self.assertIn(f"{REPO}/blob/windows/main/{manual}", page)
                self.assertTrue((ROOT / manual).is_file())
                self.assertIn(f"{REPO}/issues", page)

    def test_notes(self):
        notes = read("docs/release-notes-template.md")
        for part in notes.split("## Deutsch"):
            self.assertEqual(part.count("](FULL_INSTALLER_URL)"), 1)
            self.assertIn("INSTALLER_SIZE", part)
            self.assertIn("Windows 11", part)
            self.assertEqual(re.search(r"\]\(([^)]+)\)", part)[1], "FULL_INSTALLER_URL")
        self.assertEqual(notes.count("](FULL_INSTALLER_URL)"), 2)
        self.assertEqual(notes.count("](CHECKSUM_URL)"), 1)
        self.assertNotRegex(notes, r"(?i)/releases/download/|\.zip\)|\.qbpkg\)")


class Isolation(unittest.TestCase):
    def test_development_only(self):
        dev = read(DEV)
        for marker in ("workflow_dispatch:", "runs-on: windows-2025",
                       f"github.repository == '{HOME}'", "tools/windows-dev-build.sh results",
                       "tools/windows-regression-audit.py", "sha256sum -c full-setup.sha256",
                       "tools/windows-candidate-evidence.py", "actions/upload-artifact@"):
            self.assertIn(marker, dev)
        self.assertIn("grep -qx 'result: ok'", read("tools/windows-dev-build.sh"))
        self.assertIn("tools/code-check.sh", read(".github/workflows/models-check.yml"))

    def test_no_signing_or_writes(self):
        flows = list((ROOT / ".github/workflows").glob("*.y*ml"))
        self.assertTrue(flows)
        for file in flows:
            with self.subTest(file=file.name):
                text = read(file)
                self.assertRegex(text, r"(?m)^permissions:\n(?:  actions: read\n)?  contents: read$")
                if file.name == "windows-packs.yml":
                    text_checked = text.split("\n  publish:\n", 1)[0]   # its one writing job: test_packs_workflow
                else:
                    text_checked = text
                if file.name != "release-windows.yml":
                    self.assertNotRegex(text_checked, r"(?i)\bsecrets\b|:\s*['\"]?write\b|write-all|gh release (create|upload)|deploy-pages@|addon-entry\.py run|make-package\.py sign")
                self.assertEqual(text.count("actions/checkout@"), text.count("persist-credentials: false"))
                for action in re.findall(r"(?m)^\s*(?:- )?uses:\s*(\S+)", text):
                    self.assertRegex(action, r"@[a-f0-9]{40}$")

    def test_packs_workflow(self):
        # Windows 0.110.0 (the owner's decision of 2026-12-24): the packs of the build are stored in this repository again. One job
        # writes, "publish"; it builds nothing, uses no key, and its script stores in this repository only and replaces nothing
        text = read(ROOT / ".github/workflows/windows-packs.yml")
        jobs = dict(re.findall(r"(?ms)^  ([a-z-]+):\n(.*?)(?=^  [a-z-]+:\n|\Z)", text.split("\njobs:\n", 1)[1]))
        self.assertEqual(list(jobs), ["list", "pack", "publish"])
        self.assertIn("if: github.repository == 'Shelin-boop/Quillbinder_Collection'", jobs["list"])
        for name, body in jobs.items():
            with self.subTest(job=name):
                self.assertEqual(name == "publish", bool(re.search(r":\s*write\b", body)))
                self.assertEqual(name == "publish", "win-deps-pack.sh upload" in body)
                self.assertNotRegex(body, r"(?i)\bsecrets\b|write-all|environment:|gh release (create|upload)|deploy-pages@|make-package\.py sign")
        publish = jobs["publish"]
        self.assertEqual(re.findall(r"(?m)^      ([a-z-]+): write$", publish), ["contents"])
        self.assertNotRegex(publish, r"win-pack-build|vcvars|vcpkg|cmake|windows-2025")
        script = read(ROOT / "packaging/windows/win-deps-pack.sh")
        upload = script[script.index("\nupload)\n"):]
        self.assertIn("REPO=Shelin-boop/Quillbinder_Collection", script)
        self.assertIn('if [ "${GITHUB_REPOSITORY:-}" != "$REPO" ]; then', upload)
        self.assertIn("--prerelease --latest=false", upload)
        self.assertNotIn("--clobber", script)
        self.assertNotIn("Quillbinder_Windows", script)

    def test_packs_upload_elsewhere_refused(self):
        # a copy of the repository (or a run by hand) stores nothing: the script stops before it asks GitHub anything
        bash = shutil.which("bash")
        if not bash or sys.platform == "win32":
            self.skipTest("bash of the static check only")
        with tempfile.TemporaryDirectory() as out:
            for where in ("", "somebody/Quillbinder_Collection", "Shelin-boop/Quillbinder_Windows"):
                with self.subTest(repository=where):
                    env = {"PATH": os.environ.get("PATH", ""), "GITHUB_REPOSITORY": where}
                    r = subprocess.run([bash, str(ROOT / "packaging/windows/win-deps-pack.sh"), "upload", "aiengine", out], env=env,
                                       capture_output=True, text=True, timeout=60)
                    self.assertEqual(r.returncode, 2, r.stderr)
                    self.assertIn("are stored by the workflow of Shelin-boop/Quillbinder_Collection only", r.stderr)

    def test_release_workflow(self):
        # Windows 0.109.1: the one workflow that signs and publishes; started by hand on windows/main only, the keys only in
        # jobs of the release environment, writes only in "publish" (releases) and "download-page" (the page)
        text = read(ROOT / ".github/workflows/release-windows.yml")
        jobs = dict(re.findall(r"(?ms)^  ([a-z-]+):\n(.*?)(?=^  [a-z-]+:\n|\Z)", text.split("\njobs:\n", 1)[1]))
        self.assertEqual(list(jobs), ["version", "build", "translation-server", "sign-packages", "assemble", "sources", "sign-checksums", "publish",
                                      "update-file", "download-page"])
        self.assertIn("github.event_name == 'workflow_dispatch'", jobs["version"])
        self.assertIn("github.ref == 'refs/heads/windows/main'", jobs["version"])
        for name, body in jobs.items():
            with self.subTest(job=name):
                if "secrets." in body or "make-package.py sign" in body:
                    self.assertIn("    environment: release\n", body)
                self.assertEqual(name in ("publish", "download-page"), bool(re.search(r":\s*write\b", body)))
                self.assertEqual(name == "publish", "gh release create" in body or "gh release upload" in body)
                self.assertEqual(name == "download-page", "deploy-pages@" in body)
        self.assertIn("--latest=false", jobs["publish"])
        # 0.116.0: a release that has its setup program is found under the file's new name, and under the one it had before
        pattern = re.search(r"grep -qE -- '([^']+)'; then", jobs["version"])[1]
        for name, there in (("Quillbinder-0.116.0-Windows.exe", True), ("Quillbinder-0.115.0-full-beta-windows-x64-setup.exe", True),
                            ("Quillbinder-0.116.0-Windows-Translation-Server.exe", False), ("full-setup.sha256", False)):
            self.assertEqual(bool(re.search(pattern, name)), there, name)
        self.assertNotIn("Quillbinder_Windows", text)
        # release run 51050413816: an add-ons page without file links must not fail the page, and a page-only run carries
        # the update file its release run signed
        self.assertIn("site/addons/index.html | sort -u || echo", jobs["download-page"])
        self.assertIn("if: ${{ inputs.page_only && inputs.update_run != '' }}", jobs["download-page"])
        self.assertIn("run-id: ${{ inputs.update_run }}", jobs["download-page"])
        # 2027-01-01: update_only makes the update file again for the published release; it builds nothing and leaves the release alone
        for name in ("build", "translation-server", "publish"):
            self.assertRegex(jobs[name], r"(?m)^    if: \$\{\{ .*!inputs\.update_only \}\}$")
        self.assertIn("    if: ${{ inputs.update_only }}\n", jobs["update-file"])
        self.assertIn("needs.update-file.result == 'success'", jobs["download-page"])

    def test_update_file_between_two_releases(self):
        # 2027-01-01: Android's and Windows' releases were approved in the same minute; the update file online was Android's, with the
        # older Windows version in it, and Windows' run ended green. The page job's own lines decide here
        text = read(ROOT / ".github/workflows/release-windows.yml")
        page = text.split("\n  download-page:\n", 1)[1]
        script = textwrap.dedent(re.search(r"verdict=.*<<'PY'\n(.*?)^          PY$", page, re.S | re.M)[1])

        def feed(date, windows, android):
            return {"date": date, "systems": {"windows-x64": {"program": {"version": windows}}, "android-arm64": {"program": {"version": android}}}}

        early, late = "2027-01-01T07:24:00Z", "2027-01-01T09:13:44Z"
        for mine, published, verdict in ((feed(late, "0.115.0", "0.114.0"), feed(early, "0.114.0", "0.114.0"), "new"),
                                         (feed(early, "0.115.0", "0.114.0"), feed(late, "0.114.0", "0.115.0"), "behind"),
                                         (feed(late, "0.115.0", "0.114.0"), feed(early, "0.114.0", "0.115.0"), "behind"),
                                         (feed(early, "0.115.0", "0.115.0"), feed(late, "0.115.0", "0.115.0"), "kept"),
                                         (feed(early, "0.9.0", "0.115.0"), feed(late, "0.115.0", "0.115.0"), "kept")):
            with self.subTest(verdict=verdict), tempfile.TemporaryDirectory() as tmp:
                files = [Path(tmp) / "mine.json", Path(tmp) / "published.json"]
                for file, content in zip(files, (mine, published)):
                    file.write_text(json.dumps(content), encoding="utf-8")
                r = subprocess.run([sys.executable, "-I", "-c", script, *map(str, files)], capture_output=True, text=True)
                self.assertEqual((r.returncode, r.stdout.strip()), (0, verdict), r.stderr)
        last = page.rsplit("\n      - ", 1)[1]
        self.assertIn("steps.page.outputs.update == 'behind'", last)
        self.assertIn("exit 1", last)

    def test_server_is_tested_in_a_release(self):
        # Windows 0.110.0: the release's gate asks for Quillbinder's tests only, so the job that makes the translation server's setup
        # program runs the server's own tests first, always, and nothing is put together or signed when one of them fails
        text = read(ROOT / ".github/workflows/release-windows.yml")
        jobs = dict(re.findall(r"(?ms)^  ([a-z-]+):\n(.*?)(?=^  [a-z-]+:\n|\Z)", text.split("\njobs:\n", 1)[1]))
        job = jobs["translation-server"]
        self.assertIn("packaging/windows/win-translation-server.sh results\n", job)
        self.assertNotIn("continue-on-error", job)
        self.assertNotIn("QB_TS_", job)
        self.assertRegex(jobs["assemble"], r"needs: \[.*\btranslation-server\b.*\]")
        script = read(ROOT / "packaging/windows/win-translation-server.sh")
        at = [script.find(line) for line in ("\nbuild build-ts-tests ON qb_translation_server_tests qbai || finish\n", "\ncheck tests ",
                                             "\nbuild build-ts OFF $ID qbai || finish\n")]   # (at the line's start: under no condition)
        self.assertNotIn(-1, at)
        self.assertEqual(at, sorted(at))
        self.assertEqual(set(re.findall(r"\bQB_TS_[A-Z]+", script)), {"QB_TS_REAL", "QB_TS_ENGINE", "QB_TS_MODEL", "QB_TS_FIREWALL"})
        self.assertRegex(script, r"(?m)^finish$")


class Addon(unittest.TestCase):
    def test_unsigned_windows_package(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "addon"
            payload = src / "payload/engine/lib"
            payload.mkdir(parents=True)
            data = b"offline test fixture"
            (payload / "test.dll").write_bytes(data)
            (src / "manifest.json").write_text(json.dumps(
                dict(id="test-addon", name="Test", version="1.0")), encoding="utf-8")
            package = Path(tmp) / "test-addon-windows.qbpkg"
            subprocess.run([sys.executable, "-I", "tools/make-package.py", "addon",
                            "--platform", "windows-x64", str(src), str(package)],
                           cwd=ROOT, check=True)
            with zipfile.ZipFile(package) as archive:
                manifest = json.loads(archive.read("manifest.json"))
                self.assertEqual(manifest["platform"], "windows-x64")
                self.assertEqual(manifest["kind"], "addon")
                entry, = manifest["files"]
                self.assertEqual(entry["path"], "engine/lib/test.dll")
                self.assertEqual(entry["sha256"], hashlib.sha256(data).hexdigest())
                self.assertEqual(archive.read("payload/" + entry["path"]), data)
                self.assertNotIn("manifest.sig", archive.namelist())


class Offer(unittest.TestCase):
    def test_full_only(self):
        tool = ROOT / "tools/update-feed.py"
        var = runpy.run_path(str(tool))["cmake_var"]
        version, label = var("APP_VERSION_WINDOWS"), var("APP_VERSION_LABEL_WINDOWS")
        suffix = "-" + label if label else ""
        name = f"Quillbinder-{version}-Windows.exe"
        tag = f"v{version}-windows{suffix}"
        with tempfile.TemporaryDirectory() as tmp:
            dist = Path(tmp) / "files"
            dist.mkdir()
            out = Path(tmp) / "feed.json"
            def generate():
                return subprocess.run([sys.executable, "-I", str(tool), "--dist", str(dist),
                                       "--out", str(out), "--repo", REPO, "--tag", tag,
                                       "--system", "windows-x64", "--windows-full-only"],
                                      capture_output=True, cwd=ROOT)
            for wrong in (name, f"Quillbinder-{version}-full{suffix}-windows-x64-setup.exe", "installer.zip", "other.apk",
                          name.replace(version, "0.0.1"), "update.qbpkg"):
                (dist / wrong).write_bytes(b"" if wrong == name else b"fixture")
                self.assertEqual(generate().returncode, 2, wrong)
                self.assertFalse(out.exists())
                (dist / wrong).unlink()
            data = b"offline installer fixture"
            (dist / name).write_bytes(data)
            (dist / "symbols.zip").write_bytes(data)
            self.assertEqual(generate().returncode, 2)
            self.assertFalse(out.exists())
            (dist / "symbols.zip").unlink()
            result = generate()
            self.assertEqual(result.returncode, 0, result.stderr)
            systems = json.loads(out.read_bytes())["systems"]
            self.assertEqual(list(systems), ["windows-x64"])
            program = systems["windows-x64"]["program"]
            self.assertEqual((program["version"], program["label"]), (version, label))
            self.assertFalse({"setup", "update", "appimage", "apk"} & program.keys())
            self.assertEqual(program["setupFull"], dict(name=f"Quillbinder-{version}-full-windows-x64-setup.exe",   # (for the programs up to 0.115)
                 size=len(data),
                sha256=hashlib.sha256(data).hexdigest(),
                url=f"https://github.com/{REPO}/releases/download/{tag}/{name}"))

            render = runpy.run_path(str(ROOT / "tools/windows-release-draft.py"))["draft"]
            stage = Path(tmp)
            checks = stage / "full-setup.sha256"
            checks.write_text(hashlib.sha256(data).hexdigest() + "  " + name + "\n")
            body = render(stage, out, tag)
            self.assertIn("INTERNAL TEMPLATE", body)
            self.assertEqual(body.count(program["setupFull"]["url"]), 2)
            self.assertIn(f"/{tag}/full-setup.sha256)", body)
            # Windows 0.110.0: the translation server, a program of its own beside the one setup of Quillbinder
            server = stage / "server"
            server.mkdir()
            other = f"Quillbinder-{version}-Windows-Translation-Server.exe"
            (server / other).write_bytes(b"the server")
            sums = server / "translation-server.sha256"
            sums.write_text(hashlib.sha256(b"the server").hexdigest() + " *" + other + "\n")
            both = render(stage, out, tag, server=server)
            self.assertEqual(both.count(f"/{tag}/{other})"), 2)
            self.assertEqual(both.count(f"/{tag}/translation-server.sha256)"), 2)
            self.assertLess(both.index(program["setupFull"]["url"]), both.index(other))
            self.assertEqual(both.replace(both[both.index("## Quillbinder Translation Server"):both.rindex("---\n")], ""), body)
            sums.write_text("0" * 64 + "  " + other)
            with self.assertRaisesRegex(ValueError, "server"):
                render(stage, out, tag, server=server)
            for wrong_tag in (tag + "-wrong", "../bad"):
                with self.assertRaises(ValueError):
                    render(stage, out, wrong_tag)
            (dist / name).write_bytes(data + b"X")
            with self.assertRaisesRegex(ValueError, "sha256"):
                render(stage, out, tag)
            checks.write_text(hashlib.sha256(data + b"X").hexdigest() + "  " + name)
            with self.assertRaisesRegex(ValueError, "Feed"):
                render(stage, out, tag)


if __name__ == "__main__":
    unittest.main()
