# shellcheck shell=bash
# Sourced by the tablet runners (android-system-test.sh, android-tests.sh, android-lsx.sh).
# (Android 0.106.0, the Android phase) "am start" right after an install or "pm clear" can answer
# "Error: Activity class {...} does not exist." (Android 16, shard 13 of the full system test of 2026-12-16: the runner then
# waited three minutes for a list of cases that never came). The start is asked again while Android answers so: 3 s apart,
# 60 s at most. Returns 1 when Android still names no such activity; the answer of the last try is in <answer file>.
qb_start_app() { # <adb> <package/activity> <answer file>
  local tries=0
  while :; do
    "$1" shell am start -W -n "$2" > "$3" 2>&1
    grep -qE 'does not exist|Error type 3' "$3" || return 0
    tries=$((tries + 1))
    [ "$tries" -ge 20 ] && return 1
    sleep 3
  done
}
