#!/usr/bin/env bash
# Disposable Windows runner only. Never export this build or its test key.
set -euo pipefail
[[ ${GITHUB_ACTIONS:-} == true && ${RUNNER_OS:-} == Windows && ${QB_PRODUCTION_CHECK:-} == true ]]
umask 077
key=$(mktemp)
trap 'rm -f "$key"' EXIT
openssl genpkey -algorithm ed25519 -out "$key"
pub=$(openssl pkey -in "$key" -pubout -outform DER | tail -c 32 | od -An -v -tx1 | tr -d '[:space:]')
[[ ${#pub} == 64 ]]
# Restore the checkout even on failure. The compiled verifier and the package
# verifier must trust only the same temporary key for this rehearsal.
git diff --quiet HEAD -- src/core/Signing.cpp
trap 'rm -f "$key"; git show HEAD:src/core/Signing.cpp > src/core/Signing.cpp' EXIT
sed -i -E "s/(constexpr char kReleaseKey\[\] = \x22)[0-9a-f]{64}/\\1$pub/" src/core/Signing.cpp
grep -Fq "$pub" src/core/Signing.cpp
bash tools/windows-production-check.sh
stage=production-check/stage
mkdir rehearsal-signed
cp "$stage"/packages/*.qbpkg rehearsal-signed/
QB_SIGNING_KEY_FILE="$(cygpath -w "$key")" python -I tools/make-package.py sign rehearsal-signed/*.qbpkg > production-check/sign.log
rm -f "$key"
rc=0
bash packaging/windows/win-release.sh "$stage" rehearsal-signed rehearsal >production-check/assembly.log 2>&1 || rc=$?
grep -Eo '^check [a-zA-Z0-9_-]+: (ok|FAIL)|^checks: .*|^setup checks: .*' rehearsal/summary.txt || true
if [[ -f rehearsal/setup-run.log ]]; then
    grep -Eo '^check [a-zA-Z0-9_-]+: FAIL' rehearsal/setup-run.log || true
fi
[[ $rc == 0 ]]
(cd rehearsal/files && sha256sum -c ../full-setup.sha256)
python -I tools/update-feed.py --system windows-x64 --windows-full-only --repo Shelin-boop/Quillbinder_Collection --tag rehearsal --dist rehearsal/files --out rehearsal/feed.json
python -I tools/windows-release-draft.py rehearsal rehearsal/feed.json rehearsal > rehearsal/draft.md
echo "Offline full installer and release draft verified"
