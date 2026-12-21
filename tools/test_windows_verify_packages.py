"""Exercise the Windows packaging boundary using a disposable key and copied tools."""
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile


def package(kind, name, data):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        z.writestr("manifest.json", '{"kind":"' + kind + '"}')
        z.writestr(name, data)
    return buf.getvalue()


class PackageVerification(unittest.TestCase):
    def test_round_trip(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tools = root / "tools"
            src, dst = root / "stage", root / "signed"
            for folder in (tools, src, dst, root / "src/core"):
                folder.mkdir(parents=True)
            for name in ("make-package.py", "windows-verify-packages.py"):
                shutil.copy(Path(__file__).with_name(name), tools)
            key = root / "temporary.pem"
            subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", key], check=True)
            pub = subprocess.check_output(["openssl", "pkey", "-in", key, "-pubout", "-outform", "DER"])
            anchor = root / "src/core/Signing.cpp"
            anchor.write_text('constexpr char kReleaseKey[] = "' + pub[-32:].hex() + '";')
            original = src / "bundle.qbpkg"
            signed = dst / original.name

            def bundle(data):
                return package("bundle", "packages/core.qbpkg", package("core", "payload", data))

            def check():
                return subprocess.run([sys.executable, "-I", tools / "windows-verify-packages.py",
                                       src, dst], capture_output=True)

            original.write_bytes(bundle(b"one"))
            signed.write_bytes(original.read_bytes())
            self.assertNotEqual(check().returncode, 0)
            subprocess.run([sys.executable, "-I", tools / "make-package.py", "sign", signed],
                           env=dict(os.environ, QB_SIGNING_KEY_FILE=str(key)), check=True,
                           stdout=subprocess.DEVNULL)
            result = check()
            self.assertEqual(result.returncode, 0, result.stderr)
            renamed = signed.rename(dst / "unrelated.qbpkg")
            self.assertIn(b"names differ", check().stderr)
            renamed.rename(signed)
            original.write_bytes(bundle(b"two"))
            self.assertIn(b"contents changed", check().stderr)
            original.write_bytes(bundle(b"one"))
            anchor.write_text('constexpr char kReleaseKey[] = "' + "00" * 32 + '";')
            self.assertNotEqual(check().returncode, 0)
