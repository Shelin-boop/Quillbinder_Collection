#!/bin/bash
# The suites' real-model checks with the published models (0.100.0): Read Aloud's small voices (v0100i), Qwen3-TTS 1.7B
# with a style clip of models-6 (v0100c) and Whisper large-v3-turbo (v0990m); 0.105.0: Handwriting's line model (v0105b). For a test machine with about 12 GB of memory
# and a build with the engines (libqbai; libqbvoice: tools/build-qbvoice.sh linux <build>/qbvoice, else its checks are left out).
#   tools/real-model-checks.sh [build dir] [models dir]      (default build and /workspace/real-models)
# The model files (about 3.6 GB) are downloaded once from this repository's releases (and Whisper's from the address in
# the catalog) and checked against the SHA-256 of resources/ai/models.json; a file that does not match is deleted and the
# script stops. Prints one line per suite and its FAIL lines; ends with "real-model checks: <n> suite(s) failed".
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=$(cd "${1:-$ROOT/build}" && pwd)
M=${2:-/workspace/real-models}
SHOTS=${QB_REAL_SHOTS:-/tmp/qb-real-shots}
mkdir -p "$M/qwen" "$M/whisper" "$M/clips" "$M/hw" "$SHOTS"
REL=https://github.com/Shelin-boop/Quillbinder_Collection/releases/download

# <id> <folder>: every file of a catalog entry, as "<url> <folder>/<name> <sha256>"
list() {
    # (Windows 0.100.0) Python writes CR LF on Windows: the lines without their CR, or the SHA-256 never matches
    python3 -I - "$ROOT/resources/ai/models.json" "$1" "$2" "$REL" <<'EOF' | tr -d '\r'
import json, sys
path, mid, folder, rel = sys.argv[1:5]
d = json.load(open(path, encoding="utf-8"))
ms = d.get("models", d) if isinstance(d, dict) else d
m = next(x for x in ms if x.get("id") == mid)
for f in m["files"]:
    url = f.get("url") or f"{rel}/{m.get('release', 'models-5')}/{f.get('asset') or f['name']}"
    print(url, f"{folder}/{f['name']}", f["sha256"])
EOF
}
fetch() {  # <url> <file> <sha256>
    local url=$1 file=$M/$2 sha=$3
    # (Windows 0.100.0) the file on standard input: GNU sha256sum marks a name with backslashes (a Windows path) with a
    # leading "\" in front of the checksum
    if [ -f "$file" ] && [ "$(sha256sum < "$file" | cut -d' ' -f1)" = "$sha" ]; then return 0; fi
    rm -f "$file.part"
    curl -fsSL --retry 3 -o "$file.part" "$url" || { echo "DOWNLOAD FAILED $2 ($url)"; rm -f "$file.part"; exit 2; }
    [ "$(sha256sum < "$file.part" | cut -d' ' -f1)" = "$sha" ] || { echo "CHECKSUM FAILED $2"; rm -f "$file.part"; exit 2; }
    mv "$file.part" "$file"
}
SMALL="pocket-en pocket-de pocket-fr pocket-es pocket-it pocket-pt pocket-nl phonon-en"
SPECS=()
languages="en de es fr pt it ru"
if [ -n "${QB_VOICE_GROUP:-}" ]; then
    case "$QB_VOICE_GROUP" in female|male) ;; *) exit 2 ;; esac
    case "$QB_VOICE_MODEL" in
        qwen3-tts-1.7b-q8) SPECS+=("$QB_VOICE_MODEL qwen") ;;
        qwen3-tts-0.6b-q8) SPECS+=("$QB_VOICE_MODEL qwen06") ;;
        *) exit 2 ;;
    esac
    export QB_V0106C_ONLY="$QB_VOICE_MODEL"
    voices=()
    for lang in $languages; do
        for n in 1 2 3; do voices+=("$lang:$QB_VOICE_GROUP$n"); done
    done
    export QB_V0106C_VOICES="$(IFS=,; echo "${voices[*]}")"
else
    SPECS+=("qwen3-tts-1.7b-q8 qwen" "styles-en clips" "handwriting-ppocrv6-small hw")
    for m in $SMALL; do mkdir -p "$M/$m"; SPECS+=("$m $m"); done
    if [ -n "${QB_WINDOWS_MODEL_TEST:-}" ]; then
        for l in en de; do
            mkdir -p "$M/wordlist-$l"
            SPECS+=("wordlist-$l wordlist-$l")
        done
        export QB_V0106C_ONLY="${SMALL// /,}"
        unset QB_V0106C_VOICES
    else
        SPECS+=("whisper-large-v3-turbo-q8 whisper" "qwen3-tts-0.6b-q8 qwen06")
    fi
fi
mkdir -p "$M/qwen06" "$M/packs"
if [ -z "${QB_WINDOWS_MODEL_TEST:-}" ] || [ -n "${QB_VOICE_GROUP:-}" ]; then
    for l in $languages; do SPECS+=("voices-$l packs" "styles-$l packs"); done
fi
failed=0
for spec in "${SPECS[@]}"; do
    # shellcheck disable=SC2086
    if ! list $spec | while read -r url file sha; do fetch "$url" "$file" "$sha"; done; then
        # The Windows job has a fresh model directory. Still exercise independent suites.
        [ -n "${QB_WINDOWS_MODEL_TEST:-}" ] || exit 2
        failed=$((failed + 1))
    fi
done
echo "models: $(du -sh "$M" | cut -f1) in $M"

# a reference clip for Qwen3-TTS: the first clip of the English style pack (no text: the clip's voice alone)
CLIP=$(find "$M/clips/x" -name '*.wav' 2>/dev/null | sort | head -1)
if [ -z "$CLIP" ] && [ -f "$M/clips/read-aloud-styles-en.zip" ]; then
    rm -rf "$M/clips/x" && mkdir -p "$M/clips/x"
    # (Windows 0.100.0: Git Bash has no unzip; Python unpacks it there)
    if command -v unzip > /dev/null; then (cd "$M/clips/x" && unzip -q ../read-aloud-styles-en.zip)
    else python -I -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$M/clips/read-aloud-styles-en.zip" "$M/clips/x"; fi
    CLIP=$(find "$M/clips/x" -name '*.wav' | sort | head -1)
fi

run() {  # <suite> <env ...>
    local s=$1; shift
    local exe=$B/tests/qb_${s}_tests log=$SHOTS/$s.log
    [ -f "$exe.exe" ] && exe=$exe.exe   # (Windows 0.100.0: the same checks on a Windows machine, windows-system-test.yml)
    [ -x "$exe" ] || { echo "$s: no test program $exe"; failed=$((failed + 1)); return; }
    # each suite with a data folder and a home of its own, as the full test gives them: on Windows the test programs are
    # portable and shared their data folder beside them, so the Kokoro model that v0100i installs made v0100c's check
    # "the engine but not the model" find a usable model
    local h d
    h=$(mktemp -d "${TMPDIR:-/tmp}/qbreal.XXXX")
    d=$h/data
    command -v cygpath > /dev/null && d=$(cygpath -m "$d")   # (a Windows program reads a Windows path)
    env QT_QPA_PLATFORM=offscreen QB_NO_UPDATE_CHECK=1 QB_DATA_DIR="$d" HOME="$h" XDG_RUNTIME_DIR="$h" "$@" \
        timeout "${QB_REAL_SUITE_LIMIT:-3600}" "$exe" "$SHOTS/$s" > "$log" 2>&1   # (Windows 0.106.0: GitHub's machines need longer for v0106c)
    local rc=$?
    if [ -n "${QB_WINDOWS_MODEL_TEST:-}" ]; then
        if [ "$s" = v0106c ]; then
            python -I "$ROOT/tools/windows-voice-audit.py" "$log" || failed=$((failed + 1))
        fi
        local passed rejected skips
        passed=$(grep -c '^PASS' "$log")
        rejected=$(grep -c '^FAIL' "$log")
        skips=$(grep -Ec '^[[:space:]]*SKIP' "$log")
        echo "$s: rc=$rc, $passed PASS, $rejected FAIL, $skips SKIP"
        grep -nE '^(FAIL|SKIP)' "$log" | cut -d: -f1 | head -20 | sed "s/^/$s failed or skipped line /"
        if [ "$rc" != 0 ] || [ "$passed" -eq 0 ] || [ "$rejected" -ne 0 ] || [ "$skips" -ne 0 ] ||
           ! tr -d '\r' < "$log" | grep -x '0 failure(s)' >/dev/null; then
            failed=$((failed + 1))
        fi
        return
    fi
    echo "$s: rc=$rc, $(grep -c '^PASS' "$log") PASS, $(grep -c '^FAIL' "$log") FAIL, $(grep -c '^SKIP' "$log") SKIP; $(tail -n 1 "$log" | cut -c1-80)"
    grep -E '^(FAIL|SKIP)' "$log" | cut -c1-200 | head -12
    { [ $rc = 0 ] && tail -n 3 "$log" | grep -q ' 0 failure(s)\|^0 failure(s)'; } || failed=$((failed + 1))
}
VL=$B/qbvoice/lib/libqbvoice.so.1
grep -q avx2 /proc/cpuinfo 2> /dev/null && [ -f "$B/qbvoice/lib/libqbvoice-avx2.so.1" ] && VL=$B/qbvoice/lib/libqbvoice-avx2.so.1
# (Windows 0.104.0) on a Windows machine qbvoice.dll of tools/build-qbvoice.sh windows (GitHub's machines have AVX2), as a Windows path
if [ -f "$B/qbvoice/lib/qbvoice.dll" ]; then
    VL=$B/qbvoice/lib/qbvoice.dll
    [ -f "$B/qbvoice/lib/qbvoice-avx2.dll" ] && VL=$B/qbvoice/lib/qbvoice-avx2.dll
    command -v cygpath > /dev/null && VL=$(cygpath -m "$VL")
fi
[ -f "$VL" ] || { VL=""; echo "small voices: no libqbvoice in $B/qbvoice (tools/build-qbvoice.sh): their real-model checks are left out"; }
if [ -z "${QB_VOICE_GROUP:-}" ]; then
    if [ -n "${QB_WINDOWS_MODEL_TEST:-}" ]; then
        for l in en de; do
            cp "$M/wordlist-$l/wordlist-$l.tsv.gz" "$M/hw/" || failed=$((failed + 1))
        done
    fi
    run v0100i QB_V0100I_REAL_DIR="$M" QB_V0100I_REAL_LIB="$VL"
    if [ -z "${QB_WINDOWS_MODEL_TEST:-}" ]; then run v0100s; fi
    run v0100c QB_V0100C_REAL_DIR="$M/qwen" QB_V0100C_REAL_CLIP="$CLIP" QB_V0100C_REAL_CLIP_TEXT=""
    if [ -n "${QB_WINDOWS_MODEL_TEST:-}" ]; then
        run v0990o QB_HW_MODELS="$M/hw"
    else
        run v0990m QB_V0990M_REAL="$M/whisper/ggml-large-v3-turbo-q8_0.bin"
    fi
    # (Windows 0.106.0, item 276 on Windows) QB_REAL_BRUSH_WRITERS=<n>: v0105b also reads n real writers' lines of BRUSH (research use
    # only), downloaded into the models folder (outside the repository) by tools/brush-lines.py at each run, as rc8 did by hand
    BRUSH=()
    if [ -n "${QB_REAL_BRUSH_WRITERS:-}" ]; then
        bj=$M/brush-lines.json
        command -v cygpath > /dev/null && bj=$(cygpath -m "$bj")
        if python3 -I "$(dirname "$0")/brush-lines.py" fetch "$bj" "$QB_REAL_BRUSH_WRITERS" > "$SHOTS/brush-fetch.log" 2>&1; then
            BRUSH=(QB_HW_BRUSH="$bj")
        else
            echo "v0105b: the writers' lines could not be fetched"
            failed=$((failed + 1))
        fi
    fi
    run v0105b QB_HW_MODELS="$M/hw" "${BRUSH[@]}"   # 0.105.0 (item 251): the writer's own last layer, trained on drawn lines; 276 with BRUSH
fi
run v0106c QB_V0106C_REAL_DIR="$M" QB_V0106C_REAL_LIB="$VL"   # 0.106.2 (items 221, 275): every voice of every model, its sentences and its loudness
echo "real-model checks: $failed suite(s) failed"
[ $failed = 0 ]
