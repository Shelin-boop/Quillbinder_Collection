#!/usr/bin/env bash
# The Translation Helper's real model on a Windows machine (Windows 0.110.0): Hy-MT3 7B small (3 GB) from this repository's release,
# as the add-on's catalog names it (parts and SHA-256), and the suite translator's section "the real model" with it: eight texts
# through the helper's own code, qbai.dll and llama.dll. For a machine with about 8 GB of free memory; started by windows-dev.yml with
# the input real_translation, after the build.
#
#   packaging/windows/win-real-translation.sh <build dir> <folder for the model> <log>
#
# Runs in Git Bash with Qt's bin folder on the PATH. Ends with 0 when the suite did, with the real model tried.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd)
M=$(cygpath -u "$2"); mkdir -p "$M"; M=$(cd "$M" && pwd)
LOG=$(cygpath -u "$3")
PY=$(command -v python3 || command -v python)
"$PY" -I - "$ROOT/addons/translation-proofreading/source/resources/catalog.json" <<'EOF' | tr -d '\r' > "$M/list.txt"
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
m = next(x for x in d["models"] if x["id"] == "hy-mt3-7b-small")
f = next(x for x in m["files"] if x["name"].endswith(".gguf"))
print("whole", f["name"], f["sha256"])
for p in f["parts"]:
    print("part", f"https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/{m['release']}/{p['asset']}", p["sha256"])
EOF
name=$(awk '$1 == "whole" { print $2 }' "$M/list.txt")
sum=$(awk '$1 == "whole" { print $3 }' "$M/list.txt")
rm -f "$M/$name"
while read -r _ url sha; do
    curl -fsSL --retry 3 -o "$M/part" "$url"
    echo "$sha  $M/part" | sha256sum -c --quiet
    cat "$M/part" >> "$M/$name"; rm -f "$M/part"
done < <(grep '^part ' "$M/list.txt")
echo "$sum  $M/$name" | sha256sum -c --quiet
echo "the model: $name, $(du -m "$M/$name" | cut -f1) MB, its SHA-256 as in the catalog"
export QB_TRANSLATOR_REAL_LIB=$(cygpath -m "$B/qbai/qbai.dll") QB_TRANSLATOR_REAL_MODEL=$(cygpath -m "$M/$name")
export QB_DATA_DIR=$(cygpath -m "$M/data")
export PATH="$B/qbai:$PATH"   # (the engine's own DLLs lie beside qbai.dll)
rc=0
( cd "$B/tests" && timeout 2400 ./qb_translator_tests.exe "$(cygpath -w "$M")" ) > "$LOG" 2>&1 || rc=$?
tr -d '\r' < "$LOG" | sed -n '/the real model/,$p' | cut -c1-300
[ "$rc" -eq 0 ] && tr -d '\r' < "$LOG" | grep -q '^PASS.*Hy-MT3 loads' && tr -d '\r' < "$LOG" | tail -1 | grep -qx '0 failure(s)'
