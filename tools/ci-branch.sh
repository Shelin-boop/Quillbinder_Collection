#!/bin/bash
# The raw output of a test workflow on a branch of its own, "ci/<name>" (0.109.0, the audit of 2026-12-18, item 386; the Android line
# since Android 0.109.1: android-ci, android-suites, android-st, android-wan and the tablet's join code on wan-peer): no longer a
# pre-release on the Releases page, where writers look for downloads. A branch is not shown there, anyone can read it (git, or
# https://github.com/<repo>/tree/ci/<name>), and a Claude Code session reads it as it read the pre-release. Each run starts the
# branch anew (one commit, force-pushed); the files of the run are added in commits on top of it (several machines at once: up to
# five tries each, on the branch's newest state). The workflow's own token writes; a push made with it starts no workflow.
#
#   tools/ci-branch.sh reset <name> <notes>         a new branch whose only file, NOTES, holds <notes>
#   tools/ci-branch.sh notes <name> <notes>         NOTES replaced
#   tools/ci-branch.sh put <name> <file> ...        the files added (by their names; a file of the same name is replaced)
#   tools/ci-branch.sh remove <name> <file name> ... those files taken away
#   tools/ci-branch.sh get <name> <pattern> <dir>   the files whose names match <pattern> into <dir> (none: nothing)
#   tools/ci-branch.sh show <name>                  prints NOTES ("" when there is no branch)
#
# reset, notes, put and remove need GH_TOKEN (contents: write); all need GH_REPO (owner/name).
set -euo pipefail
cmd=${1:?"reset, notes, put, remove, get or show"}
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
    git -C "$W" checkout -q --orphan run
    printf '%s\n' "$notes" > "$W/NOTES"
    git -C "$W" add NOTES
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
    echo "ci-branch: reset, notes, put, remove, get or show" >&2
    exit 2
    ;;
esac
