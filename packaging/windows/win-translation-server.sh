#!/usr/bin/env bash
# Quillbinder Translation Server for Windows (translation-server/): builds it, tests it and makes its setup program. Apart from
# Quillbinder's own build (win-ci.sh), so that neither waits for the other.
#
#   packaging/windows/win-translation-server.sh <results dir>
#
# Runs in Git Bash on GitHub's Windows machine inside MSVC's environment, with Qt and vcpkg as win-ci.sh has them
# (.github/workflows/windows-translation-server.yml; release-windows.yml with QB_TS_STAGE=release).
# QB_TS_STAGE=release: without the test build. QB_TS_REAL=yes: also translates with the real model (3 GB, about 8 GB of memory).
# The checks install the setup program, open Windows Firewall for it and remove everything again: for a machine that is thrown away.
# Result: <results>/Quillbinder-Translation-Server-<version>[-<label>]-windows-x64-setup.exe, translation-server.sha256 (its SHA-256),
# summary.txt with the lines "check <name>: ok|FAIL <why>", "checks: ...", "result: ok|...", pictures of the window in shots/.
# Exit status 0 only when everything passed.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
mkdir -p "$1" || exit 1
OUT=$(cd "$1" && pwd)
STAGE=${QB_TS_STAGE:-test}
SUM="$OUT/summary.txt"
: > "$SUM"
say() { echo "$*" | tee -a "$SUM"; }
ok=0
failed=0
pass() { say "check $1: ok"; ok=$((ok + 1)); }
fail() { say "check $1: FAIL $2"; failed=$((failed + 1)); }
finish() {
    say "checks: $ok ok, $failed failed"
    if [ "$failed" -eq 0 ] && [ "$ok" -gt 0 ]; then
        say "result: ok"
        exit 0
    fi
    say "result: checks failed"
    exit 1
}
# check <name> <why not> <command ...>: the command says whether it is so
check() {
    local name=$1 why=$2
    shift 2
    if "$@"; then pass "$name"; else fail "$name" "$why"; fi
}
t0=$(date +%s)
mins() { echo "$(( ($(date +%s) - t0) / 60 )) min"; }
value() { sed -n "s/^set($1 \"\(.*\)\")/\1/p" CMakeLists.txt | tr -d '\r'; }
line() { tr -d '\r' | tr '\n' ' ' | head -c "${1:-400}"; }
ID=quillbinder-translation-server
NAME="Quillbinder Translation Server"
VER=$(value APP_VERSION_WINDOWS)
LABEL=$(value APP_VERSION_LABEL_WINDOWS)
SETUP="Quillbinder-Translation-Server-$VER${LABEL:+-$LABEL}-windows-x64-setup"
say "version: $VER $LABEL, stage $STAGE, commit ${GITHUB_SHA:-local}"
QT=$(cygpath -m "$QT_ROOT_DIR")
VCPKG=$(cygpath -m "$VCPKG_INSTALLATION_ROOT")

# ---- the pinned packs (win-ci.sh has the same): the encryption, and the AI engine with its Vulkan module
QB_WIN_PACKS="$(grep -v '^[[:space:]]*#' packaging/windows/win-packs.txt)"
export QB_WIN_PACKS
for pack in crypto:QB_CRYPTO_DIR aiengine:QB_AI_ENGINE_DIR; do
    d="$PWD/.pack-ts-${pack%%:*}"
    if [ -e "$d" ] || bash packaging/windows/win-deps-pack.sh get "${pack%%:*}" "$d" > "$OUT/${pack%%:*}-pack.log" 2>&1; then
        export "${pack##*:}=$(cygpath -m "$d")"
    else
        fail "pack-${pack%%:*}" "$(tail -1 "$OUT/${pack%%:*}-pack.log")"
    fi
done
[ "$failed" -eq 0 ] || finish

# ---- the build: <folder> <tests ON|OFF> <targets>
build() {
    local dir=$1 tests=$2 launcher="" rc
    shift 2
    command -v sccache > /dev/null && launcher=sccache
    cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe \
        ${launcher:+-DCMAKE_CXX_COMPILER_LAUNCHER=$launcher} -DCMAKE_PREFIX_PATH="$QT" \
        -DCMAKE_TOOLCHAIN_FILE="$VCPKG/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET="$VCPKG_TRIPLET" \
        -DQB_BUILD_TESTS="$tests" -DQB_TEST_SWITCHES="$tests" > "$OUT/$dir-configure.log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then
        fail "$dir-configure" "rc=$rc: $(grep -iE 'error' -A4 "$OUT/$dir-configure.log" | head -8 | line 600)"
        return 1
    fi
    cmake --build "$dir" --target "$@" -- -k 0 > "$OUT/$dir.log" 2>&1
    rc=$?
    grep -E ': (fatal )?error [A-Z]+[0-9]+|error LNK' "$OUT/$dir.log" | sort -u | head -40 >> "$SUM"
    if [ $rc -ne 0 ]; then
        fail "$dir" "rc=$rc"
        return 1
    fi
    pass "$dir"
    say "$dir: $(mins)"
}

# the small model as the catalog names it: its parts on this repository's release, checked by their SHA-256
real_model() { # <folder>
    local m=$1 name sum url sha
    mkdir -p "$m"
    python -I - addons/translation-proofreading/source/resources/catalog.json <<'PY' | tr -d '\r' > "$m/list.txt"
import json, sys
m = next(x for x in json.load(open(sys.argv[1], encoding="utf-8"))["models"] if x["id"] == "hy-mt3-7b-small")
f = next(x for x in m["files"] if x["name"].endswith(".gguf"))
print("whole", f["name"], f["sha256"])
for p in f["parts"]:
    print("part", f"https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/{m['release']}/{p['asset']}", p["sha256"])
PY
    name=$(awk '$1 == "whole" { print $2 }' "$m/list.txt")
    sum=$(awk '$1 == "whole" { print $3 }' "$m/list.txt")
    [ -n "$name" ] || return 1
    : > "$m/$name"
    while read -r _ url sha; do
        curl -fsSL --retry 3 -o "$m/part" "$url" && echo "$sha  $m/part" | sha256sum -c --quiet || return 1
        cat "$m/part" >> "$m/$name"
        : > "$m/part"
    done < <(grep '^part ' "$m/list.txt")
    echo "$sum  $m/$name" | sha256sum -c --quiet || return 1
    QB_TS_MODEL=$(cygpath -m "$m/$name")
    export QB_TS_MODEL
}

# ---- its tests
if [ "$STAGE" != release ]; then
    build build-ts-tests ON qb_translation_server_tests qbai || finish
    QB_TS_ENGINE=$(cygpath -m "$PWD/build-ts-tests/qbai/qbai.dll")
    export QB_TS_ENGINE
    if [ "${QB_TS_REAL:-}" = yes ]; then
        real_model "$(cygpath -u "${RUNNER_TEMP:-/tmp}")/ts-model" > "$OUT/real-model.log" 2>&1 || fail real-model "$(tail -2 "$OUT/real-model.log" | line)"
    fi
    mkdir -p "$OUT/shots"
    # (the tests make a real rule and look whether Windows Firewall has it; it may be off on such a machine)
    MSYS_NO_PATHCONV=1 netsh advfirewall set allprofiles state on > "$OUT/firewall-on.log" 2>&1
    export QB_TS_FIREWALL=1
    # (Qt's DLLs through the PATH; the C++ runtime is on the machine)
    PATH="$(cygpath -u "$QT_ROOT_DIR")/bin:$PATH" timeout 1500 build-ts-tests/translation-server/qb_translation_server_tests.exe \
        "$(cygpath -w "$OUT/shots")" > "$OUT/tests.txt" 2>&1
    rc=$?
    tr -d '\r' < "$OUT/tests.txt" | grep -A3 '^FAIL' | head -60 >> "$SUM"
    say "tests: $(grep -c '^PASS' "$OUT/tests.txt") passed, $(grep -c '^FAIL' "$OUT/tests.txt") failed, rc=$rc ($(mins))"
    tests_ended_well() { [ "$rc" -eq 0 ] && [ "$(tr -d '\r' < "$OUT/tests.txt" | tail -1)" = "0 failure(s)" ]; }
    check tests "rc=$rc, last line: $(tail -1 "$OUT/tests.txt" | line 200)" tests_ended_well
    if [ "${QB_TS_REAL:-}" = yes ]; then
        check real-translation "not done" grep -q '^PASS.*a real translation comes back' "$OUT/tests.txt"
        tr -d '\r' < "$OUT/tests.txt" | grep -A1 'a real translation comes back' >> "$SUM"
    fi
fi

# ---- the program folder, without the test switches
build build-ts OFF $ID qbai || finish
DIST="dist-ts/$NAME"
[ ! -e dist-ts ] || { fail program-folder "dist-ts is there already: start in a fresh checkout"; finish; }
mkdir -p "$DIST/engine" "$DIST/licenses/ai-engine"
cp "build-ts/translation-server/$ID.exe" "$DIST/"
"$QT/bin/windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-opengl-sw "$DIST/$ID.exe" > "$OUT/deploy.log" 2>&1
check deploy "$(tail -2 "$OUT/deploy.log" | line)" test $? -eq 0
for d in "$(cygpath -u "${VCToolsRedistDir:-}")"/x64/Microsoft.VC*.CRT; do
    [ -d "$d" ] && cp "$d"/*.dll "$DIST/"
done
# what this program does not use (as win-ci.sh for Quillbinder, and the pictures' formats it never opens)
( cd "$DIST" && rm -f vc_redist.x64.exe dxcompiler.dll dxil.dll Qt6Pdf.dll imageformats/q{tiff,icns,tga,wbmp,pdf,webp,gif,jpeg}.dll )
# the AI engine: the same libraries as in the package "AI Engine" (win-addons.sh)
cp build-ts/qbai/qbai.dll "$(cygpath -u "$QB_AI_ENGINE_DIR")"/bin/*.dll "$DIST/engine/"
cp "$(cygpath -u "$QB_AI_ENGINE_DIR")"/licenses/LICENSE-*.txt addons/ai-engine/payload/engine/licenses/*.txt "$DIST/licenses/ai-engine/"
cp LICENSE "$DIST/LICENSE.txt"
cp THIRD-PARTY.md "$DIST/licenses/"
cp -r resources/licenses-windows "$DIST/licenses/libraries"
cat > "$DIST/licenses/README.txt" <<TEXT
$NAME $VER for Windows
Part of Quillbinder: GPL-3.0-or-later (LICENSE.txt). Its source code: https://github.com/Shelin-boop/Quillbinder_Collection

libraries\   Qt, the C++ runtime and the libraries linked into the program: index.json names each one with its license, its text and its
             source. (The list is Quillbinder's; the dictionaries and Qt PDF in it are not in this program.)
ai-engine\   the libraries in the folder "engine": ggml, whisper.cpp, llama.cpp and qwentts.cpp (MIT), Sonic (Apache-2.0), miniaudio
             (public domain or MIT-0), llamafile's sgemm (MIT); built from their sources by packaging/windows/win-ai-engine.sh:
             $(tr -d '\r' < "$(cygpath -u "$QB_AI_ENGINE_DIR")/version.txt")
The models are not part of the program: its window downloads them (Hy-MT3 by Tencent, Apache-2.0).
TEXT
check engine "no Vulkan module or no llama.dll: no graphics card could be used" test -f "$DIST/engine/ggml-vulkan.dll" -a -f "$DIST/engine/llama.dll"
check tls "Qt's TLS plug-in is missing: no model could be downloaded" test -f "$DIST/tls/qschannelbackend.dll"
no_switch() { ! grep -aq "$1" "$DIST/$ID.exe"; }
check no-test-switches "a test switch is in the program" no_switch QB_TEST_TS_STARTLIST
( cd "$DIST" && find . -type f | sort ) > "$OUT/files.txt"
say "program folder: $(wc -l < "$OUT/files.txt") files, $(du -sm "$DIST" | cut -f1) MiB ($(mins))"

# ---- the setup program (the compiler as win-setup.sh finds it; a byte order mark, so that the German texts are read as UTF-8)
eval "$(sed -n '/^find_iscc() {/,/^}/p' packaging/windows/win-setup.sh)"
ISCC=$(find_iscc)
if [ -z "$ISCC" ]; then
    choco install innosetup -y --no-progress > "$OUT/choco.log" 2>&1
    ISCC=$(find_iscc)
fi
[ -n "$ISCC" ] || { fail setup-compiler "no ISCC.exe"; finish; }
ISS="$OUT/$ID-setup.iss"
{ printf '\xef\xbb\xbf'; cat packaging/windows/$ID-setup.iss; } > "$ISS"
MSYS_NO_PATHCONV=1 "$ISCC" /Q "/DAppVer=$VER" "/DAppLabel=$LABEL" "/DSourceDir=$(cygpath -w "$PWD/$DIST")" "/DOutDir=$(cygpath -w "$OUT")" "/DOutName=$SETUP" \
    "/DIconFile=$(cygpath -w "$PWD/translation-server/resources/$ID.ico")" "$(cygpath -w "$ISS")" > "$OUT/setup-compile.log" 2>&1
rc=$?
if [ $rc -ne 0 ] || [ ! -s "$OUT/$SETUP.exe" ]; then
    fail setup-built "rc=$rc $(grep -iE 'error|line' "$OUT/setup-compile.log" | head -4 | line)"
    finish
fi
pass setup-built
say "setup: $(du -m "$OUT/$SETUP.exe" | cut -f1) MB ($(mins))"

# ---- the setup program, as a writer uses it (this machine's user has the administrator's rights: Windows does not ask here)
APP="$(cygpath -u "$LOCALAPPDATA")/Programs/$NAME"
DATA="$(cygpath -u "$LOCALAPPDATA")/$ID"
PORT=50574
RUNKEY='HKCU\Software\Microsoft\Windows\CurrentVersion\Run'
run_setup() { MSYS_NO_PATHCONV=1 timeout 600 "$OUT/$SETUP.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART "/TASKS=firewall" "/LOG=$(cygpath -w "$OUT/$1.log")"; }
rule() { MSYS_NO_PATHCONV=1 netsh advfirewall firewall show rule "name=$NAME" verbose 2> /dev/null | tr -d '\r'; }
rules() { rule | grep -c '^Rule Name:'; }
answers() { (exec 3<> "/dev/tcp/127.0.0.1/$PORT") 2> /dev/null; }
running() { MSYS_NO_PATHCONV=1 tasklist /FO CSV /NH /FI "IMAGENAME eq $ID.exe" 2> /dev/null | grep -qi "$ID"; }
ended() { ! running; }
wait_until() { # <seconds> <command>
    local i=0
    while ! "$2" && [ $i -lt "$1" ]; do sleep 1; i=$((i + 1)); done
    "$2"
}
tree() { ( cd "$1" && find . -type f ! -iname 'unins*' | LC_ALL=C sort | while IFS= read -r f; do echo "$(sha256sum < "$f" | cut -d' ' -f1) $f"; done ); }

tree "$DIST" > "$OUT/tree-source.txt"
run_setup setup-run
rc=$?
tree "$APP" > "$OUT/tree-installed.txt" 2> /dev/null
installed() { [ "$rc" -eq 0 ] && cmp -s "$OUT/tree-source.txt" "$OUT/tree-installed.txt"; }
check setup-installs "rc=$rc $(diff "$OUT/tree-source.txt" "$OUT/tree-installed.txt" | head -4 | line)" installed
rule > "$OUT/firewall-rule.txt"
rule_fits() { grep -q "$PORT" "$OUT/firewall-rule.txt" && grep -q 5353 "$OUT/firewall-rule.txt" && grep -qF "$(cygpath -w "$APP/$ID.exe")" "$OUT/firewall-rule.txt"; }
check firewall-rule "$(head -20 "$OUT/firewall-rule.txt" | line)" rule_fits
check start-menu "no entry" test -f "$(cygpath -u "$APPDATA")/Microsoft/Windows/Start Menu/Programs/$NAME.lnk"

"$APP/$ID.exe" > "$OUT/server-run.txt" 2>&1 &
wait_until 40 answers
starts() { answers && [ -f "$DATA/device.json" ]; }
check starts "nobody answers at port $PORT; its folder: $(ls "$DATA" 2>&1 | line)" starts
key_is_kept() { [ ! -f "$DATA/server.key" ] && MSYS_NO_PATHCONV=1 cmdkey /list 2> /dev/null | grep -q "$NAME"; }
check key-in-credential-manager "its folder: $(ls "$DATA" 2>&1 | line)" key_is_kept
sleep 5
check keeps-running "$(line 300 < "$OUT/server-run.txt")" running
# the packed program on the machine's screen
powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms,System.Drawing; \$b = [System.Windows.Forms.SystemInformation]::VirtualScreen; \$p = New-Object System.Drawing.Bitmap \$b.Width, \$b.Height; [System.Drawing.Graphics]::FromImage(\$p).CopyFromScreen(\$b.Location, [System.Drawing.Point]::Empty, \$b.Size); \$p.Save('$(cygpath -m "$OUT")/desktop.png')" > /dev/null 2>&1

# an update over the running server: it is ended, a missing file comes back, the devices stay
( cd "$APP" && rm -f LICENSE.txt )
run_setup setup-update
rc=$?
tree "$APP" > "$OUT/tree-installed.txt"
updated() { installed && ended && [ -f "$DATA/device.json" ]; }
check setup-updates-running-server "rc=$rc $(tail -3 "$OUT/setup-update.log" | line)" updated
check firewall-rules-not-doubled "$(rules) rules" test "$(rules)" -eq 2

# the uninstaller, over a running server that starts with Windows
MSYS_NO_PATHCONV=1 reg add "$RUNKEY" /v "$NAME" /t REG_SZ /d "x" /f > /dev/null
"$APP/$ID.exe" --background > /dev/null 2>&1 &
wait_until 40 answers
check starts-again "nobody answers at port $PORT" answers
MSYS_NO_PATHCONV=1 timeout 300 "$APP/unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
rc=$?
gone() { [ ! -e "$APP/$ID.exe" ] && ended; }
wait_until 60 gone
check uninstalls "rc=$rc $(ls "$APP" 2>&1 | head -5 | line)" gone
check uninstall-closes-firewall "$(rule | head -5 | line)" test "$(rules)" -eq 0
no_start_entry() { ! MSYS_NO_PATHCONV=1 reg query "$RUNKEY" /v "$NAME" > /dev/null 2>&1; }
check uninstall-start-entry "the entry is still there" no_start_entry
check uninstall-keeps-devices "deleted without a question" test -f "$DATA/device.json"

( cd "$OUT" && sha256sum "$SETUP.exe" > translation-server.sha256 )
say "time: $(mins)"
finish
