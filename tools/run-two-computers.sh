#!/bin/bash
# rc8 (items 272 to 274): system test cases on two computers in one network (S-F11 ...). One computer runs the agent, which starts
# and drives its device's program; the other runs the cases, which drive their own program and talk to the agent. Live Sync runs as
# installed on both (its own port 50573 and its discovery), so the two must reach each other: the agent's port, Live Sync's port,
# and discovery's packets (mDNS) between the two addresses.
#
#   tools/run-two-computers.sh agent [port]                       the other computer (default port 47700); ends after the cases
#   tools/run-two-computers.sh cases <agent address:port> [ids]   this computer (default S-F11); results as tools/run-crashsafe.sh
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
B=${QB_BUILD:-build}
BIN=$ROOT/$B/tests/qb_crashsafe_tests
[ -x "$BIN" ] || { echo "no $BIN: build first"; exit 2; }
case "${1:-}" in
agent)
    port=${2:-47700}
    dir=${QB_CS_OUT:-$B/crashsafe-results}/agent
    rm -rf "$dir"
    mkdir -p "$dir/home"
    h=$(mktemp -d /tmp/qbag.XXXX)
    HOME=$h XDG_RUNTIME_DIR=$h QB_SKIP_FIRST_START=1 QB_CS_PROFILE=${QB_CS_PROFILE:-quick} \
        timeout -k 30 "${QB_CS_AGENT_LIMIT:-7200}" xvfb-run -a -s "-screen 0 1920x1080x24" "$BIN" --remote-agent "$port" "$dir" > "$dir/agent.log" 2>&1
    rc=$?
    echo "agent rc=$rc (log: $dir/agent.log)"
    rm -rf "$h"
    exit $rc
    ;;
cases)
    partner=${2:?the agent address:port}
    shift 2
    [ $# -gt 0 ] || set -- S-F11
    QB_CS_PARTNER=$partner exec tools/run-crashsafe.sh "$@"
    ;;
*)
    sed -n '2,10p' "$0"
    exit 2
    ;;
esac
