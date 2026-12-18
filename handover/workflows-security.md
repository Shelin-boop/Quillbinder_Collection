kind: changed
areas: other
files: .github/workflows/release.yml, .github/workflows/system-test.yml, .github/workflows/wan-peer.yml, .github/workflows/fuzz.yml, .github/dependabot.yml, tools/ci-branch.sh
suites: stshard, deps, handover
state: finished

The release's build uses no cache, there are no untested releases any more, the test workflows write their raw output to branches (ci/linux-st, ci/wan-peer) instead of pre-releases and only their writing jobs may write, a weekly run fuzzes every reader, and Dependabot watches the pinned actions.
