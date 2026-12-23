#!/bin/bash
# Joins the shards' summaries of one run of the Linux system test (0.99.0):
#   tools/system-test-join.sh <folder with the <n>-st-summary.txt files> <run id> [planned shards]
# Writes <folder>/<run id>-st-summary.txt: the totals first, then every shard's lines in shard order. A shard that left no
# summary is named as missing.
set -u
DIR=$1
RUN=$2
PLANNED=${3:-0}
OUT=$DIR/$RUN-st-summary.txt
shopt -s nullglob
files=()
for f in "$DIR"/[0-9]*-st-summary.txt; do
    # a shard's number is below the number of shards (a joined file of a run is named with the run's long id)
    n=$(basename "$f" -st-summary.txt)
    # (Windows 0.106.0's proof: two runs at once on two branches share the pre-release, and a shard's file of the other run was
    # joined into this one, whose summary then reported the other run's empty shards as clean; a shard's file that names
    # another run (its line "run=<id>") is no part of this run, and that shard counts as missing)
    other=$(sed -n 's/^run=\([0-9]*\)$/\1/p' "$f" | tail -1)
    if [ -n "$other" ] && [ "$other" != "$RUN" ]; then
        rm -f "$f"
        continue
    fi
    if [ "$PLANNED" -gt 0 ]; then [ "$n" -lt "$PLANNED" ] && files+=("$f"); else [ "${#n}" -le 3 ] && files+=("$f"); fi
done
[ ${#files[@]} -gt 0 ] && mapfile -t files < <(printf '%s\n' "${files[@]}" | sort -V)
cases=0 bad=0 failures=0 planned=0 missing="" ran="" badids="" every=""
for ((i = 0; i < PLANNED; i++)); do
    [ -f "$DIR/$i-st-summary.txt" ] || missing="$missing $i"
done
# a case's line begins with its id ("S-D05e rc=0 verify=0 ..."); the runner's own last line "crashsafe rc=0" is none (0.105.0: it was
# counted as a case, and as one with failures, in every shard)
caseline='^[A-Z]+-[A-Za-z0-9]+ rc='
for f in "${files[@]}"; do
    c=$(grep -cE "$caseline" "$f")
    b=$(grep -E "$caseline" "$f" | grep -vc ' fail=0 ')
    t=$(grep -E "$caseline" "$f" | sed -n 's/.* fail=\([0-9]*\) .*/\1/p' | awk '{s += $1} END {print s + 0}')
    p=$(sed -n 's/^planned=\([0-9]*\)$/\1/p' "$f" | tail -1)
    # (2026-12-23) by name: the cases that ended, those with failures, and the run's whole list, for tools/release-gate.py
    ran="$ran $(grep -E "$caseline" "$f" | cut -d' ' -f1 | xargs)"
    badids="$badids $(grep -E "$caseline" "$f" | grep -v ' fail=0 ' | cut -d' ' -f1 | xargs)"
    [ -n "$every" ] || every=$(sed -n 's/^list=//p' "$f" | tail -1 | tr ',' ' ')
    planned=$((planned + ${p:-$c}))
    cases=$((cases + c))
    bad=$((bad + b))
    failures=$((failures + ${t:-0}))
done
# 0.105.0 (item 247): failed counts the cases with failures, the planned cases that never ended and the shards that left nothing
notended=$((planned > cases ? planned - cases : 0))
nmissing=$(echo $missing | wc -w)
# the cases that did not end, or that a lost machine never began; without the list only their number is known ("missing-...")
left=""
for i in $every; do case " $ran " in *" $i "*) ;; *) left="$left $i" ;; esac; done
[ -n "$every" ] || [ "$((notended + nmissing))" = 0 ] || left="missing-machines:$nmissing missing-cases:$notended"
{
    echo "result: run $RUN: ${#files[@]} of ${PLANNED:-?} shard(s) reported, $cases case(s) ended, $bad with failures ($failures failure(s))"
    [ -n "$missing" ] && echo "missing shards:$missing"
    [ "$notended" -gt 0 ] && echo "not ended: $notended of $planned planned case(s)"
    echo "ended=$cases"
    echo "failed=$((bad + notended + nmissing))"
    echo "failedcases=$(echo $badids $left | tr ' ' ',')"
    echo "ran=$(echo $ran | tr ' ' ',')"
    [ -z "$every" ] || echo "known=yes"   # (the run's list: every case that did not pass has its name above)
    for f in "${files[@]}"; do
        echo
        echo "== shard $(basename "$f" -st-summary.txt)"
        cat "$f"
    done
} > "$OUT"
cat "$OUT" | head -3
