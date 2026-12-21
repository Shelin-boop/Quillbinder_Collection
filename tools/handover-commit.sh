#!/bin/bash
# Puts RELEASE_HANDOVER.md into the root of main and takes the entry files it used out of handover/, in one commit
# (0.108.0, item 367; tools/release-handover.py writes both files). Run by the release workflows after the release.
#
#   tools/handover-commit.sh <RELEASE_HANDOVER.md> <list of the entries it used> <tag>
#
# Needs GH_TOKEN, the workflow's own token (a push made with it starts no workflow; the message carries [skip ci] as
# well), and GH_REPO. main may have moved on meanwhile: the commit is made on its newest state, three tries. Ends with
# 1 when the push failed; the release is not touched here.
set -euo pipefail
[ $# -eq 3 ] || { echo "usage: $0 <RELEASE_HANDOVER.md> <used entries> <tag>" >&2; exit 2; }
: "${GH_TOKEN:?}" "${GH_REPO:?}"
TAG=$3
KEEP=$(mktemp -d)
trap 'rm -rf "$KEEP"' EXIT
cp "$1" "$KEEP/RELEASE_HANDOVER.md"
cp "$2" "$KEEP/used.txt"
cd "$(git rev-parse --show-toplevel)"
URL="https://x-access-token:${GH_TOKEN}@github.com/${GH_REPO}.git"
for attempt in 1 2 3; do
    git fetch -q "$URL" main
    git checkout -q -f -B release-handover FETCH_HEAD
    cp "$KEEP/RELEASE_HANDOVER.md" RELEASE_HANDOVER.md
    while IFS= read -r p; do
        case "$p" in handover/*.md) git rm -q --ignore-unmatch -- "$p" ;; esac
    done < "$KEEP/used.txt"
    git add RELEASE_HANDOVER.md
    if git diff --cached --quiet; then
        echo "RELEASE_HANDOVER.md: main has it already"
        exit 0
    fi
    git -c user.name="github-actions[bot]" -c user.email="41898282+github-actions[bot]@users.noreply.github.com" \
        commit -q -m "RELEASE_HANDOVER.md of $TAG [skip ci]"
    if git push -q "$URL" HEAD:refs/heads/main; then
        echo "RELEASE_HANDOVER.md of $TAG on main: $(git rev-parse HEAD)"
        exit 0
    fi
    echo "push to main failed (try $attempt)"
    sleep $((attempt * 10))
done
echo "::error title=RELEASE_HANDOVER.md::the commit to main failed; the release keeps its file"
exit 1
