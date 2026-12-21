#!/usr/bin/env bash
# Exercise the production configuration on an ephemeral Windows runner.
# Keep all payloads, symbols and raw build diagnostics on the runner.
set -euo pipefail
cd "$(dirname "$0")/.."
out=production-check
test ! -e "$out"
mkdir "$out"
export QB_WIN_STAGE=release
unset QB_WIN_ONLY QB_WIN_SWITCHES QB_WIN_SHARD QB_WIN_SUITES
rc=0
bash packaging/windows/win-ci.sh "$out" > "$out/driver.log" 2>&1 || rc=$?
if [[ -f "$out/summary.txt" ]]; then
    tr -d '\r' < "$out/summary.txt" | grep -E '^(configure: rc=|stage: [0-9]+ packages|result: (ok|release build incomplete|configure failed))' || true
fi
if [[ $rc != 0 ]] || ! grep -qx 'result: ok' "$out/summary.txt"; then
    grep -Eho '([a-zA-Z0-9_.-]+\([0-9,]+\): (fatal )?error [A-Z]+[0-9]+|error LNK[0-9]+)' "$out"/*.txt "$out"/*.log | sort -u | head -40 || true
    exit 1
fi
for option in QB_BUILD_TESTS QB_TEST_SWITCHES; do
    grep -Fxq "$option:BOOL=OFF" build/CMakeCache.txt
done
python -I - <<'PY'
import hashlib
from zipfile import ZipFile
with ZipFile('production-check/stage/program-folder.zip') as archive:
    if archive.testzip() is not None:
        raise SystemExit("Corrupt production archive")
    files = [i for i in archive.infolist() if not i.is_dir()]
    names = [i.filename.lower() for i in files]
    if len(names) != len(set(names)) or any(n.endswith(('.pdb','.pfx','.p12','.pem','.key','.dmp')) for n in names):
        raise SystemExit("Unexpected production payload")
    data = archive.read(files[names.index('quillbinder/quillbinder.exe')])
    for flag in ('QB_SKIP_FIRST_START','QB_NO_DIALOGS','QB_NATIVE_DRAG'):
        if any(flag.encode(codec) in data for codec in ('ascii','utf-16-le')):
            raise SystemExit("Test switch embedded in production executable")
    print("Production executable SHA256", hashlib.sha256(data).hexdigest(), "files", len(names))
PY
