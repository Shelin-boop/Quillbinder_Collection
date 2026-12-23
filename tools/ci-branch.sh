#!/bin/bash
# The raw output of a test workflow on a branch of its own, "ci/<name>" (0.109.0, the audit of 2026-12-18, item 386; the Android line
# since Android 0.109.1: android-ci, android-suites, android-st, android-wan and the tablet's join code on wan-peer): no longer a
# pre-release on the Releases page, where writers look for downloads. A branch is not shown there, anyone can read it (git, or
# https://github.com/<repo>/tree/ci/<name>), and a Claude Code session reads it as it read the pre-release. Each run starts the
# branch anew (one commit, force-pushed); the files of the run are added in commits on top of it (several machines at once: up to
# five tries each, on the branch's newest state). The workflow's own token writes; a push made with it starts no workflow.
#
#   tools/ci-branch.sh reset <name> <notes>         a new branch whose file NOTES holds <notes>; of the branch before only the
#                                                   records FULL and RERUNS stay
#   tools/ci-branch.sh notes <name> <notes>         NOTES replaced
#   tools/ci-branch.sh put <name> <file> ...        the files added (by their names; a file of the same name is replaced)
#   tools/ci-branch.sh remove <name> <file name> ... those files taken away
#   tools/ci-branch.sh get <name> <pattern> <dir>   the files whose names match <pattern> into <dir> (none: nothing)
#   tools/ci-branch.sh show <name>                  prints NOTES ("" when there is no branch)
#   tools/ci-branch.sh record <name> <line> [file ...]  the record of a finished run, which tools/release-gate.py reads: a line
#                                                   with "all=yes" goes to the end of FULL (its last 10 lines stay), any other one
#                                                   to the end of RERUNS (its last 60); a branch that is not there yet is made. The
#                                                   files are added with it; a file "<run>-tests.log" goes when no line names its
#                                                   run any more
#   tools/ci-branch.sh going <workflow file> [title] the commits of its runs that are still going, for the gate's --running: not this
#                                                   run, none that says ": only ..." in its title (named tests); with [title],
#                                                   only the runs whose title begins with it
#   tools/ci-branch.sh replace <workflow file> <branch or ""> [title]  ends the older ones of those runs (on that branch, when
#                                                   one is given): for a new complete run, whose software replaces theirs
#
# reset, notes, put, remove and record need GH_TOKEN (contents: write), going and replace need it too (actions: read, and write
# for replace); all need GH_REPO (owner/name).
set -euo pipefail
cmd=${1:?"reset, notes, put, remove, get, show, record, going or replace"}
if [ "$cmd" = going ] || [ "$cmd" = replace ]; then
    wf=${2:?"the workflow's file name"}
    if [ "$cmd" = going ]; then on=""; title=${3:-}; else on=${3-}; title=${4:-}; fi
    gh api "repos/${GH_REPO:?}/actions/workflows/$wf/runs?per_page=50" \
        --jq '.workflow_runs[] | select(.status != "completed") | "\(.id) \(.head_sha) \(.head_branch) \(.display_title | split("\n")[0])"' \
        | while read -r id sha branch name; do
            [ "$id" = "${GITHUB_RUN_ID:-}" ] && continue
            case "$name" in *": only "*) continue ;; "$title"*) ;; *) continue ;; esac
            if [ "$cmd" = going ]; then echo "$sha"; continue; fi
            { [ -z "$on" ] || [ "$branch" = "$on" ]; } && [ "$id" -lt "${GITHUB_RUN_ID:?}" ] || continue
            gh api -X POST "repos/$GH_REPO/actions/runs/$id/cancel" > /dev/null && echo "ended the run $id of ${sha:0:12}: this one replaces it"
        done | { if [ "$cmd" = going ]; then sort -u | tr '\n' ' '; else cat; fi; }
    exit 0
fi
name=${2:?"the name: android-ci, android-suites, android-st, android-wan or wan-peer"}
case "$name" in *[!a-z0-9-]*|'') echo "ci-branch: a name of small letters, digits and dashes" >&2; exit 2 ;; esac
BR=ci/$name
: "${GH_REPO:?}"
PUB="https://github.com/${GH_REPO}.git"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
git -C "$W" init -q
git -C "$W" config user.name "github-actions[bot]"
git -C "$W" config user.email "41898282+github-actions[bot]@users.noreply.github.com"
url() { echo "https://x-access-token:${GH_TOKEN:?}@github.com/${GH_REPO}.git"; }
fetch() { git -C "$W" fetch -q --depth 1 "$1" "refs/heads/$BR" 2>/dev/null; }

case $cmd in
reset)
    notes=${3:?"the notes"}
    kept=()
    if fetch "$(url)"; then
        for f in FULL RERUNS; do
            if git -C "$W" show "FETCH_HEAD:$f" > "$W/$f" 2>/dev/null; then kept+=("$f"); else rm -f "$W/$f"; fi
        done
    fi
    git -C "$W" checkout -q --orphan run
    printf '%s\n' "$notes" > "$W/NOTES"
    git -C "$W" add NOTES "${kept[@]}"
    git -C "$W" commit -q -m "$name: a new run [skip ci]"
    git -C "$W" push -q -f "$(url)" "HEAD:refs/heads/$BR"
    ;;
notes | put | remove)
    shift 2
    [ $# -ge 1 ] || { echo "ci-branch: $cmd needs notes or files" >&2; exit 2; }
    for attempt in 1 2 3 4 5; do
        fetch "$(url)" || { echo "ci-branch: no branch $BR (reset comes first)"; exit 1; }
        git -C "$W" checkout -q -f -B run FETCH_HEAD
        if [ "$cmd" = notes ]; then
            printf '%s\n' "$1" > "$W/NOTES"
        elif [ "$cmd" = remove ]; then
            for f in "$@"; do
                case "$f" in */* | NOTES) ;; *) rm -f "$W/$f" ;; esac
            done
        else
            for f in "$@"; do
                [ -f "$f" ] || continue
                # (Android 0.109.1) GitHub refuses a push with a file over 100 MB: such a file stays out, with a line in its place
                if [ "$(stat -c %s "$f")" -gt $((95 * 1024 * 1024)) ]; then
                    echo "ci-branch: $(basename "$f") is too large for the branch ($(stat -c %s "$f") bytes): left out" >&2
                    continue
                fi
                cp "$f" "$W/$(basename "$f")"
            done
        fi
        git -C "$W" add -A
        git -C "$W" diff --cached --quiet && exit 0
        git -C "$W" commit -q -m "$name: $cmd [skip ci]"
        git -C "$W" push -q "$(url)" "HEAD:refs/heads/$BR" && exit 0
        sleep $((attempt * 3 + RANDOM % 5))
    done
    echo "ci-branch: $cmd on $BR failed"
    exit 1
    ;;
record)
    line=${3:?"the line"}
    file=RERUNS; keep=60
    case " $line " in *" all=yes "*) file=FULL; keep=10 ;; esac
    for attempt in 1 2 3 4 5; do
        if fetch "$(url)"; then git -C "$W" checkout -q -f -B run FETCH_HEAD; else git -C "$W" checkout -q --orphan run 2>/dev/null || true; fi
        { cat "$W/$file" 2>/dev/null || true; printf '%s\n' "$line"; } | tail -n "$keep" > "$W/.record"
        mv "$W/.record" "$W/$file"
        for f in "${@:4}"; do [ -f "$f" ] && cp "$f" "$W/$(basename "$f")"; done
        for f in "$W"/*-tests.log; do
            [ -f "$f" ] || continue
            r=$(basename "$f" -tests.log)
            grep -qsE -- " run=$r( |\$)" "$W/FULL" "$W/RERUNS" || rm -f "$f"
        done
        git -C "$W" add -A
        git -C "$W" commit -q -m "$name: record [skip ci]"
        git -C "$W" push -q "$(url)" "HEAD:refs/heads/$BR" && exit 0
        sleep $((attempt * 3 + RANDOM % 5))
    done
    echo "ci-branch: record on $BR failed"
    exit 1
    ;;
get)
    pat=${3:?"a pattern"}
    dir=${4:?"a folder"}
    mkdir -p "$dir"
    fetch "$PUB" || exit 0
    git -C "$W" checkout -q -f FETCH_HEAD
    find "$W" -maxdepth 1 -type f -name "$pat" -exec cp {} "$dir/" \;
    ;;
show)
    if fetch "$PUB"; then git -C "$W" show FETCH_HEAD:NOTES; fi
    ;;
*)
    echo "ci-branch: reset, notes, put, remove, get, show, record, going or replace" >&2
    exit 2
    ;;
esac
