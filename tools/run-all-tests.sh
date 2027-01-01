#!/bin/bash
# Runs every test suite of Quillbinder and prints one line per suite.
#   tools/run-all-tests.sh [output dir] [offscreen|x11]
# Needs a build in build/ with the test switches (cmake -S . -B build -DQB_TEST_SWITCHES=ON && cmake --build build -j"$(nproc)").
# Logs: <output dir>/<suite>.<mode>.log, screenshots: <output dir>/shots-<suite>/.
# The add-on packages (the media add-ons need FFmpeg) are built first when an FFmpeg
# prefix is there: QB_FFMPEG_DIR and QB_FFMPEG_FULL_DIR (default build/ffmpeg and
# build/ffmpeg-full, see tools/get-ffmpeg.sh).
# A suite passes when its last line says "0 failure(s)" and rc=0.
# The exit status (0.65.0, audit F08): 1 when a suite failed, timed out, has no summary line or was not
# built; the last lines name them ("failed: ...", "not built: ...").
# Only some suites (names as printed below: qb_tests, ui, m6 ... m14, fixes, v017 ...):
#   QB_SUITES="v040 m13"   run these
#   QB_SAMPLE=10           add whole suites drawn at random until about 10 % of the checks are covered
#                          (counts from tests/check-counts.txt); QB_SEED=<n> repeats a draw
#   QB_SKIP_SUITES="a b"   leave these out (0.70.0; none is left out by the release workflow since 0.93.0)
# A full run in x11 mode (neither variable set) writes tests/check-counts.txt anew.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# 0.62: programs started by the suites skip the questions of the first start
export QB_SKIP_FIRST_START=1
export QB_NO_UPDATE_CHECK=1   # 0.92.0: no check for updates in a program the suites start
export MALLOC_PERTURB_=${MALLOC_PERTURB_:-85}   # 0.111.0: glibc writes over freed memory, so that a use of it shows in the results
OUT=${1:-$ROOT/build/test-results}
MODE=${2:-offscreen}
export QB_FFMPEG_DIR=${QB_FFMPEG_DIR:-$ROOT/build/ffmpeg}
export QB_FFMPEG_FULL_DIR=${QB_FFMPEG_FULL_DIR:-$ROOT/build/ffmpeg-full}   # (0.50: the add-on "Extra Video and Audio Formats")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
cd "$ROOT" || exit 1
B=build
# 0.93.0: the Python-only suites (secwatch, deps, verlines) need no build folder: when only they are asked for, nothing is
# built, no FFmpeg pack or sound server is needed, and no X server is started
PYONLY=0
if [ -n "$QB_SUITES" ] && { [ -z "$QB_SAMPLE" ] || [ "$QB_SAMPLE" = 0 ]; }; then
    PYONLY=1
    for n in $QB_SUITES; do
        case $n in secwatch|deps|verlines|stshard|models5|models6|models8|v0100q|handover|relgate|v0116u) ;; *) PYONLY=0 ;; esac
    done
fi
if [ "$PYONLY" != 1 ] && [ ! -x $B/tests/qb_tests ]; then
    echo "no build in $ROOT/$B: cmake -S . -B build -DQB_TEST_SWITCHES=ON && cmake --build build -j\$(nproc)"
    exit 1
fi
# 0.70.0 (audit A S-04): the switches are off by default; the suites need them
if [ "$PYONLY" != 1 ] && ! grep -q '^QB_TEST_SWITCHES:BOOL=ON' "$B/CMakeCache.txt" 2>/dev/null; then
    echo "the build in $ROOT/$B has no test switches: cmake -S . -B build -DQB_TEST_SWITCHES=ON, then build again"
    exit 1
fi
# which suites run: all, or QB_SUITES plus a random sample (QB_SAMPLE percent of the checks)
bin_of() { case $1 in qb_tests) echo qb_tests;; ui) echo qb_ui_tests;; menu_audit) echo qb_menu_audit;; *) echo "qb_$1_tests";; esac; }
SELECTED=""
COUNTS=""
RAN=""
finish() {
    for s in $SELECTED; do
        [[ " $RAN " == *" $s "* ]] || echo "(not run: $s; not built, or no line for it at the end of this file)"
    done
    if [ -s "$COUNTS" ]; then
        { echo "# Checks per suite on X11, written by tools/run-all-tests.sh after a full X11 run."
          echo "# $(date +%F), APP_VERSION $(sed -n 's/.*set(APP_VERSION "\{0,1\}\([0-9.]*\).*/\1/p' CMakeLists.txt | head -1)"
          cat "$COUNTS"; } > tests/check-counts.txt
    fi
    [ -n "$COUNTS" ] && rm -f "$COUNTS"
}
trap finish EXIT
if [ -n "$QB_SUITES" ] || [ -n "$QB_SAMPLE" ]; then
    SELECTED="$QB_SUITES"
    if [ -n "$QB_SAMPLE" ]; then
        [ -f tests/check-counts.txt ] || { echo "no tests/check-counts.txt: run the full suite once"; SELECTED=""; exit 1; }
        QB_SEED=${QB_SEED:-$(( (RANDOM << 15) | RANDOM ))}
        avail=""
        while read -r n c; do
            case $n in ''|\#*) continue;; esac
            [ -x "$B/tests/$(bin_of "$n")" ] && avail="$avail $n:$c"
        done < tests/check-counts.txt
        mapfile -t drawn < <(python3 -I - "$QB_SAMPLE" "$QB_SEED" $avail <<'EOF'
import random, sys
pct, seed = float(sys.argv[1]), int(sys.argv[2])
sets = [(a.split(":")[0], int(a.split(":")[1])) for a in sys.argv[3:]]
total = sum(c for _, c in sets)
random.Random(seed).shuffle(sets)
drawn, got = [], 0
for name, count in sets:
    if got >= total * pct / 100:
        break
    drawn.append(name)
    got += count
print(" ".join(drawn))
print(f"{got} of {total} checks, {100 * got / max(total, 1):.1f} %")
EOF
)
        echo "sample: seed $QB_SEED, suites ${drawn[0]} (${drawn[1]})"
        SELECTED="$SELECTED ${drawn[0]}"
    fi
    echo "suites: $(echo $SELECTED | tr ' ' '\n' | awk '!seen[$0]++' | tr '\n' ' ')"
elif [ "$MODE" = x11 ] && [ -z "$QB_SKIP_SUITES" ]; then
    COUNTS=$(mktemp)
fi
if [ "$PYONLY" != 1 ]; then
if [ -d "$QB_FFMPEG_DIR/lib" ]; then
    # FFmpeg built after the build folder was configured (0.60): CMake keeps "headers not found", and the
    # player of Media Playback would lack its format check; configure and build again first
    if [ -d "$QB_FFMPEG_DIR/include" ] && grep -q '^QB_FFMPEG_INCLUDE:PATH=.*NOTFOUND' $B/CMakeCache.txt 2>/dev/null; then
        echo "(FFmpeg is newer than the build's configuration: configuring and building again)"
        { cmake -U QB_FFMPEG_INCLUDE -S . -B $B && cmake --build $B -j"$(nproc)"; } > "$OUT/reconfigure.log" 2>&1 \
            || { echo "configuring again failed"; tail "$OUT/reconfigure.log"; }
        rm -f $B/addons-dist/media-playback.qbpkg
    fi
    # (re)built when a package is missing or older than its add-on's files (or the template tool)
    stale=0
    for d in addons/*/; do
        id=$(basename "$d")
        pkg=$B/addons-dist/$id.qbpkg
        if [ ! -f "$pkg" ] || [ -n "$(find "$d" -newer "$pkg" -not -path '*/payload/templates/*' | head -1)" ] \
           || [ $B/qb_template -nt "$pkg" ]; then
            stale=1
        fi
    done
    if [ $stale = 1 ]; then
        packaging/linux/build-addons.sh $B $B/addons-dist > "$OUT/addons.log" 2>&1 || { echo "add-ons failed"; tail "$OUT/addons.log"; }
        # the template files in the repository are made anew with new time stamps: keep the committed ones
        git checkout -- addons/*/payload/templates/ 2>/dev/null
    fi
else
    echo "(no FFmpeg in $QB_FFMPEG_DIR: add-ons not built, the media checks of m11 may fail)"
fi
# a sound server for the media tests (a null sink is enough). 0.70.0: started without the system's default.pa (-n),
# with only a null sink and the local socket: in a container (GitHub's runner) a module of default.pa that cannot load
# there could end the server, and the media checks failed; what the server says is kept in pulseaudio.log
# The server gets a home and runtime folder of its own (made here, so owned by this user): it refuses folders owned by
# another user, as the home folder of GitHub's container job may be.
PULSE_DIR=
if command -v pactl > /dev/null && ! pactl info > /dev/null 2>&1; then
    PULSE_DIR=$(mktemp -d /tmp/qbpulse.XXXX)
    HOME=$PULSE_DIR XDG_CONFIG_HOME=$PULSE_DIR/config XDG_RUNTIME_DIR=$PULSE_DIR \
        pulseaudio -n -D --exit-idle-time=-1 --system=false --log-target=stderr \
        --load="module-null-sink sink_name=qbnull" --load="module-native-protocol-unix" > "$OUT/pulseaudio.log" 2>&1 \
        || pulseaudio -D --exit-idle-time=-1 --system=false >> "$OUT/pulseaudio.log" 2>&1 || true
    # 0.90.1: wait for its socket (up to 10 s; 2 s were not always enough, and an old socket of a server that is gone
    # was taken instead: the microphone checks of v061 found "Connection refused")
    for _ in $(seq 1 20); do [ -S "$PULSE_DIR/pulse/native" ] && break; sleep 0.5; done
fi
PS=$(ls -d ${PULSE_DIR:+"$PULSE_DIR"/pulse/native} /tmp/pulse-*/native "${XDG_RUNTIME_DIR:-/nonexistent}"/pulse/native 2>/dev/null | head -1)
[ -n "$PS" ] && export PULSE_SERVER=unix:$PS
if command -v pactl > /dev/null; then
    if pactl info > /dev/null 2>&1; then
        echo "(sound server: $(pactl info 2>/dev/null | sed -n 's/^Default Sink: //p'))"
    else
        echo "(no sound server: the media checks will fail; $(tail -n 3 "$OUT/pulseaudio.log" 2>/dev/null | tr '\n' ' '))"
    fi
fi
fi   # PYONLY
run() {
    local name=$1; shift
    [ -n "$SELECTED" ] && [[ " $SELECTED " != *" $name "* ]] && return
    [[ " $QB_SKIP_SUITES " == *" $name "* ]] && { echo "$name skipped (QB_SKIP_SUITES)"; return; }
    RAN="$RAN $name"
    local log="$OUT/$name.$MODE.log"
    local start=$(date +%s)
    # every suite gets a fresh home, so settings and add-ons do not leak between suites
    local h=$(mktemp -d /tmp/qbhome.XXXX)
    if [ "$PYONLY" = 1 ]; then
        HOME=$h XDG_RUNTIME_DIR=$h timeout 1800 "$@" > "$log" 2>&1
    elif [ "$MODE" = x11 ]; then
        HOME=$h XDG_RUNTIME_DIR=$h timeout 1800 xvfb-run -a -s "-screen 0 1920x1080x24" "$@" > "$log" 2>&1
    else
        HOME=$h XDG_RUNTIME_DIR=$h QT_QPA_PLATFORM=offscreen timeout 1800 "$@" > "$log" 2>&1
    fi
    local rc=$?
    # 0.108.0: a suite that crashed (abort, arithmetic fault, segmentation fault) runs once more under gdb; the stack of the
    # crash goes into <suite>.<mode>.backtrace and its first frames into this output, so the place is known without a rerun
    if [ "$PYONLY" != 1 ] && { [ "$rc" = 134 ] || [ "$rc" = 136 ] || [ "$rc" = 139 ]; } && command -v gdb > /dev/null && [ -x "$1" ]; then
        local h2 bt="$OUT/$name.$MODE.backtrace"
        h2=$(mktemp -d /tmp/qbhome.XXXX)
        local gdbcmd=(gdb -q -batch -ex "set pagination off" -ex run -ex "bt 30" --args "$@")
        if [ "$MODE" = x11 ]; then
            HOME=$h2 XDG_RUNTIME_DIR=$h2 timeout 1800 xvfb-run -a -s "-screen 0 1920x1080x24" "${gdbcmd[@]}" > "$bt" 2>&1
        else
            HOME=$h2 XDG_RUNTIME_DIR=$h2 QT_QPA_PLATFORM=offscreen timeout 1800 "${gdbcmd[@]}" > "$bt" 2>&1
        fi
        rm -rf "$h2"
        grep -A30 "received signal" "$bt" | grep -E "received signal|^#" | head -31 | cut -c1-300 | sed 's/^/    | /'
    fi
    # checks of child runs carry a prefix: "[GStreamer] PASS ..."
    local pass=$(grep -c "^PASS\|\] PASS \|^  ok\|^ok \|\[ok\]" "$log")
    local fail=$(grep -c "^FAIL\|\] FAIL \|\[fail\]\|^  FAIL" "$log")
    local summary=$(grep -E "^[0-9]+ failure\(s\)" "$log" | tail -1)
    echo "$name rc=$rc pass=$pass fail=$fail time=$(( $(date +%s) - start ))s ${summary:-(no summary line)}"
    [ -n "$COUNTS" ] && echo "$name $((pass + fail))" >> "$COUNTS"
    grep "^FAIL\|\] FAIL " "$log" | head -5 | sed 's/^/    /'
    rm -rf "$h"
    # 0.65.0 (audit F08): the result counts for the exit status
    if [ "$rc" != 0 ] || [ "$fail" != 0 ] || [ -z "$summary" ] || [[ "$summary" != "0 failure(s)"* ]]; then
        FAILED="$FAILED $name"
    fi
}
# a suite whose program is not there counts as failed when it would run (0.65.0, audit F08: it was skipped silently)
runx() {   # runx <name> <program to look for> <command ...>
    local name=$1 prog=$2
    shift 2
    [ -n "$SELECTED" ] && [[ " $SELECTED " != *" $name "* ]] && return
    [[ " $QB_SKIP_SUITES " == *" $name "* ]] && { echo "$name skipped (QB_SKIP_SUITES)"; return; }
    if [ ! -x "$prog" ]; then
        echo "$name not built ($prog)"
        MISSING="$MISSING $name"
        return
    fi
    run "$name" "$@"
}
FAILED=""
MISSING=""
run qb_tests $B/tests/qb_tests
run ui $B/tests/qb_ui_tests "$OUT/shots-ui"
for m in 6 7 8 9 10 11 12 13 14; do   # (m15, the tutorial of 0.15 to 0.30, is gone)
    runx m$m $B/tests/qb_m${m}_tests $B/tests/qb_m${m}_tests "$OUT/shots-m$m"
done
runx fixes $B/tests/qb_fixes_tests $B/tests/qb_fixes_tests "$OUT/shots-fixes"
runx v017 $B/tests/qb_v017_tests $B/tests/qb_v017_tests "$OUT/shots-v017"
runx v018 $B/tests/qb_v018_tests $B/tests/qb_v018_tests "$OUT/shots-v018"
runx v019 $B/tests/qb_v019_tests $B/tests/qb_v019_tests "$OUT/shots-v019"
runx v020 $B/tests/qb_v020_tests $B/tests/qb_v020_tests "$OUT/shots-v020"
runx v021 $B/tests/qb_v021_tests $B/tests/qb_v021_tests "$OUT/shots-v021"
runx v0211 $B/tests/qb_v0211_tests $B/tests/qb_v0211_tests "$OUT/shots-v0211"
runx v0212 $B/tests/qb_v0212_tests $B/tests/qb_v0212_tests "$OUT/shots-v0212"
runx v040 $B/tests/qb_v040_tests $B/tests/qb_v040_tests "$OUT/shots-v040"
runx v0401 $B/tests/qb_v0401_tests $B/tests/qb_v0401_tests "$OUT/shots-v0401"
runx v0402 $B/tests/qb_v0402_tests $B/tests/qb_v0402_tests "$OUT/shots-v0402"
runx v0403 $B/tests/qb_v0403_tests $B/tests/qb_v0403_tests "$OUT/shots-v0403"
runx v050 $B/tests/qb_v050_tests $B/tests/qb_v050_tests "$OUT/shots-v050"
runx v060 $B/tests/qb_v060_tests $B/tests/qb_v060_tests "$OUT/shots-v060"
runx v0601 $B/tests/qb_v0601_tests $B/tests/qb_v0601_tests "$OUT/shots-v0601"
runx v0602 $B/tests/qb_v0602_tests $B/tests/qb_v0602_tests "$OUT/shots-v0602"
runx v0603 $B/tests/qb_v0603_tests $B/tests/qb_v0603_tests "$OUT/shots-v0603"
runx v0604 $B/tests/qb_v0604_tests $B/tests/qb_v0604_tests "$OUT/shots-v0604"
runx v0605 $B/tests/qb_v0605_tests $B/tests/qb_v0605_tests "$OUT/shots-v0605"
runx v061 $B/tests/qb_v061_tests $B/tests/qb_v061_tests "$OUT/shots-v061"
run v0611 $B/tests/qb_v0611_tests "$OUT/shots-v0611"
run v062 $B/tests/qb_v062_tests "$OUT/shots-v062"
runx v064 $B/tests/qb_v064_tests $B/tests/qb_v064_tests "$OUT/shots-v064"
runx v0641 $B/tests/qb_v0641_tests $B/tests/qb_v0641_tests "$OUT/shots-v0641"
runx v0642 $B/tests/qb_v0642_tests $B/tests/qb_v0642_tests "$OUT/shots-v0642"
runx v0650 $B/tests/qb_v0650_tests $B/tests/qb_v0650_tests "$OUT/shots-v0650"
runx v0700 $B/tests/qb_v0700_tests $B/tests/qb_v0700_tests "$OUT/shots-v0700"
runx v0810 $B/tests/qb_v0810_tests $B/tests/qb_v0810_tests "$OUT/shots-v0810"
runx v0811 $B/tests/qb_v0811_tests $B/tests/qb_v0811_tests "$OUT/shots-v0811"
runx v0812 $B/tests/qb_v0812_tests $B/tests/qb_v0812_tests "$OUT/shots-v0812"
runx v0813 $B/tests/qb_v0813_tests $B/tests/qb_v0813_tests "$OUT/shots-v0813"
runx v0900 $B/tests/qb_v0900_tests $B/tests/qb_v0900_tests "$OUT/shots-v0900"
runx v0901 $B/tests/qb_v0901_tests $B/tests/qb_v0901_tests "$OUT/shots-v0901"
runx v0902 $B/tests/qb_v0902_tests $B/tests/qb_v0902_tests "$OUT/shots-v0902"
runx v0903 $B/tests/qb_v0903_tests $B/tests/qb_v0903_tests "$OUT/shots-v0903"
runx v0904 $B/tests/qb_v0904_tests $B/tests/qb_v0904_tests "$OUT/shots-v0904"
runx v0910 $B/tests/qb_v0910_tests $B/tests/qb_v0910_tests "$OUT/shots-v0910"
runx v0911 $B/tests/qb_v0911_tests $B/tests/qb_v0911_tests "$OUT/shots-v0911"
runx v0913 $B/tests/qb_v0913_tests $B/tests/qb_v0913_tests "$OUT/shots-v0913"
runx v0920 $B/tests/qb_v0920_tests $B/tests/qb_v0920_tests "$OUT/shots-v0920"
runx v0930 $B/tests/qb_v0930_tests $B/tests/qb_v0930_tests "$OUT/shots-v0930"
runx v0930b $B/tests/qb_v0930b_tests $B/tests/qb_v0930b_tests "$OUT/shots-v0930b"
runx v0930c $B/tests/qb_v0930c_tests $B/tests/qb_v0930c_tests "$OUT/shots-v0930c"
runx v0930d $B/tests/qb_v0930d_tests $B/tests/qb_v0930d_tests "$OUT/shots-v0930d"
runx v0930e $B/tests/qb_v0930e_tests $B/tests/qb_v0930e_tests "$OUT/shots-v0930e"
runx saveas $B/tests/qb_saveas_tests $B/tests/qb_saveas_tests "$OUT/shots-saveas"
runx v0930f $B/tests/qb_v0930f_tests $B/tests/qb_v0930f_tests "$OUT/shots-v0930f"
runx v0931 $B/tests/qb_v0931_tests $B/tests/qb_v0931_tests "$OUT/shots-v0931"
runx v0940a $B/tests/qb_v0940a_tests $B/tests/qb_v0940a_tests "$OUT/shots-v0940a"
runx v0940b $B/tests/qb_v0940b_tests $B/tests/qb_v0940b_tests "$OUT/shots-v0940b"
runx v0940c $B/tests/qb_v0940c_tests $B/tests/qb_v0940c_tests "$OUT/shots-v0940c"
runx v0940d $B/tests/qb_v0940d_tests $B/tests/qb_v0940d_tests "$OUT/shots-v0940d"
runx v0950f $B/tests/qb_v0950f_tests $B/tests/qb_v0950f_tests "$OUT/shots-v0950f"
runx v0950g $B/tests/qb_v0950g_tests $B/tests/qb_v0950g_tests "$OUT/shots-v0950g"
runx v0990c $B/tests/qb_v0990c_tests $B/tests/qb_v0990c_tests "$OUT/shots-v0990c"
runx v0990g $B/tests/qb_v0990g_tests $B/tests/qb_v0990g_tests "$OUT/shots-v0990g"
runx v0990l $B/tests/qb_v0990l_tests $B/tests/qb_v0990l_tests "$OUT/shots-v0990l"
runx v0990j $B/tests/qb_v0990j_tests $B/tests/qb_v0990j_tests "$OUT/shots-v0990j"
runx v0990o $B/tests/qb_v0990o_tests $B/tests/qb_v0990o_tests "$OUT/shots-v0990o"
runx v0100f $B/tests/qb_v0100f_tests $B/tests/qb_v0100f_tests "$OUT/shots-v0100f"
runx v0100g $B/tests/qb_v0100g_tests $B/tests/qb_v0100g_tests "$OUT/shots-v0100g"
runx v0100e $B/tests/qb_v0100e_tests $B/tests/qb_v0100e_tests "$OUT/shots-v0100e"
runx v0100h $B/tests/qb_v0100h_tests $B/tests/qb_v0100h_tests "$OUT/shots-v0100h"
runx v0100k $B/tests/qb_v0100k_tests $B/tests/qb_v0100k_tests "$OUT/shots-v0100k"
runx v0100l $B/tests/qb_v0100l_tests $B/tests/qb_v0100l_tests "$OUT/shots-v0100l"
runx v0100p $B/tests/qb_v0100p_tests $B/tests/qb_v0100p_tests "$OUT/shots-v0100p"
runx v0100t $B/tests/qb_v0100t_tests $B/tests/qb_v0100t_tests "$OUT/shots-v0100t"
runx ls3 $B/tests/qb_ls3_tests $B/tests/qb_ls3_tests "$OUT/shots-ls3"
runx lsroute $B/tests/qb_lsroute_tests $B/tests/qb_lsroute_tests "$OUT/shots-lsroute"
runx v0100a $B/tests/qb_v0100a_tests $B/tests/qb_v0100a_tests "$OUT/shots-v0100a"
runx v0100d $B/tests/qb_v0100d_tests $B/tests/qb_v0100d_tests "$OUT/shots-v0100d"
runx ls4 $B/tests/qb_ls4_tests $B/tests/qb_ls4_tests "$OUT/shots-ls4"
runx ls5 $B/tests/qb_ls5_tests $B/tests/qb_ls5_tests "$OUT/shots-ls5"
runx ls6 $B/tests/qb_ls6_tests $B/tests/qb_ls6_tests "$OUT/shots-ls6"
runx ls7 $B/tests/qb_ls7_tests $B/tests/qb_ls7_tests "$OUT/shots-ls7"
runx ls8 $B/tests/qb_ls8_tests $B/tests/qb_ls8_tests "$OUT/shots-ls8"
runx ls9 $B/tests/qb_ls9_tests $B/tests/qb_ls9_tests "$OUT/shots-ls9"
runx ls10 $B/tests/qb_ls10_tests $B/tests/qb_ls10_tests "$OUT/shots-ls10"
runx lsx $B/tests/qb_lsx_tests $B/tests/qb_lsx_tests "$OUT/shots-lsx"
runx lsr $B/tests/qb_lsr_tests $B/tests/qb_lsr_tests "$OUT/shots-lsr"
runx v1101l $B/tests/qb_v1101l_tests $B/tests/qb_v1101l_tests "$OUT/shots-v1101l"
runx v0100b $B/tests/qb_v0100b_tests $B/tests/qb_v0100b_tests "$OUT/shots-v0100b"
runx v0100n $B/tests/qb_v0100n_tests $B/tests/qb_v0100n_tests "$OUT/shots-v0100n"
runx v0100u $B/tests/qb_v0100u_tests $B/tests/qb_v0100u_tests "$OUT/shots-v0100u"
runx v0100x $B/tests/qb_v0100x_tests $B/tests/qb_v0100x_tests "$OUT/shots-v0100x"
runx v0940e $B/tests/qb_v0940e_tests $B/tests/qb_v0940e_tests "$OUT/shots-v0940e"
runx v0950a $B/tests/qb_v0950a_tests $B/tests/qb_v0950a_tests "$OUT/shots-v0950a"
runx v0950b $B/tests/qb_v0950b_tests $B/tests/qb_v0950b_tests "$OUT/shots-v0950b"
runx v0950c $B/tests/qb_v0950c_tests $B/tests/qb_v0950c_tests "$OUT/shots-v0950c"
runx v0950d $B/tests/qb_v0950d_tests $B/tests/qb_v0950d_tests "$OUT/shots-v0950d"
runx v0990b $B/tests/qb_v0990b_tests $B/tests/qb_v0990b_tests "$OUT/shots-v0990b"
runx v0990d $B/tests/qb_v0990d_tests $B/tests/qb_v0990d_tests "$OUT/shots-v0990d"
runx v0990h $B/tests/qb_v0990h_tests $B/tests/qb_v0990h_tests "$OUT/shots-v0990h"
runx ls1 $B/tests/qb_ls1_tests $B/tests/qb_ls1_tests "$OUT/shots-ls1"
runx v0990e $B/tests/qb_v0990e_tests $B/tests/qb_v0990e_tests "$OUT/shots-v0990e"
runx v0990k $B/tests/qb_v0990k_tests $B/tests/qb_v0990k_tests "$OUT/shots-v0990k"
runx v0990f $B/tests/qb_v0990f_tests $B/tests/qb_v0990f_tests "$OUT/shots-v0990f"
runx welcdark $B/tests/qb_welcdark_tests $B/tests/qb_welcdark_tests "$OUT/shots-welcdark"
runx v0990n $B/tests/qb_v0990n_tests $B/tests/qb_v0990n_tests "$OUT/shots-v0990n"
runx v0990m $B/tests/qb_v0990m_tests $B/tests/qb_v0990m_tests "$OUT/shots-v0990m"
runx sticky $B/tests/qb_sticky_tests $B/tests/qb_sticky_tests "$OUT/shots-sticky"
# 1.0 (item 164): libqbwan through the test relay (tools/build-qbwan.sh with QB_QBWAN_TESTRELAY=1 builds both into build/qbwan)
runx wan1 $B/tests/qb_wan1_tests $B/tests/qb_wan1_tests
# 1.0 (card N3): Live Sync over the internet through the same test relay
runx wan2 $B/tests/qb_wan2_tests $B/tests/qb_wan2_tests "$OUT/shots-wan2"
# 1.0 (card N4): joining over the internet with a join code, the QR code, the link handler, the status icons
runx wan3 $B/tests/qb_wan3_tests $B/tests/qb_wan3_tests "$OUT/shots-wan3"
runx v0100c $B/tests/qb_v0100c_tests $B/tests/qb_v0100c_tests "$OUT/shots-v0100c"
runx v0100j $B/tests/qb_v0100j_tests $B/tests/qb_v0100j_tests "$OUT/shots-v0100j"
runx v0100s $B/tests/qb_v0100s_tests $B/tests/qb_v0100s_tests "$OUT/shots-v0100s"
runx v0100o $B/tests/qb_v0100o_tests $B/tests/qb_v0100o_tests "$OUT/shots-v0100o"
runx v0100r $B/tests/qb_v0100r_tests $B/tests/qb_v0100r_tests "$OUT/shots-v0100r"
runx v0100i $B/tests/qb_v0100i_tests $B/tests/qb_v0100i_tests "$OUT/shots-v0100i"
runx v0102a $B/tests/qb_v0102a_tests $B/tests/qb_v0102a_tests "$OUT/shots-v0102a"
runx v0103a $B/tests/qb_v0103a_tests $B/tests/qb_v0103a_tests "$OUT/shots-v0103a"
runx v0104a $B/tests/qb_v0104a_tests $B/tests/qb_v0104a_tests "$OUT/shots-v0104a"
runx v0105a $B/tests/qb_v0105a_tests $B/tests/qb_v0105a_tests "$OUT/shots-v0105a"
runx v0105b $B/tests/qb_v0105b_tests $B/tests/qb_v0105b_tests "$OUT/shots-v0105b"
runx v0106a $B/tests/qb_v0106a_tests $B/tests/qb_v0106a_tests "$OUT/shots-v0106a"
runx v0108a $B/tests/qb_v0108a_tests $B/tests/qb_v0108a_tests "$OUT/shots-v0108a"
runx v0108b $B/tests/qb_v0108b_tests $B/tests/qb_v0108b_tests "$OUT/shots-v0108b"
runx v0109a $B/tests/qb_v0109a_tests $B/tests/qb_v0109a_tests "$OUT/shots-v0109a"
runx v0109b $B/tests/qb_v0109b_tests $B/tests/qb_v0109b_tests "$OUT/shots-v0109b"
runx v1000a $B/tests/qb_v1000a_tests $B/tests/qb_v1000a_tests "$OUT/shots-v1000a"
runx v1000b $B/tests/qb_v1000b_tests $B/tests/qb_v1000b_tests "$OUT/shots-v1000b"
runx v1100a $B/tests/qb_v1100a_tests $B/tests/qb_v1100a_tests "$OUT/shots-v1100a"
runx v1100t $B/tests/qb_v1100t_tests $B/tests/qb_v1100t_tests "$OUT/shots-v1100t"
runx v0111r $B/tests/qb_v0111r_tests $B/tests/qb_v0111r_tests "$OUT/shots-v0111r"
runx v0111q $B/tests/qb_v0111q_tests $B/tests/qb_v0111q_tests "$OUT/shots-v0111q"
runx v0111n $B/tests/qb_v0111n_tests $B/tests/qb_v0111n_tests "$OUT/shots-v0111n"
runx v0112n $B/tests/qb_v0112n_tests $B/tests/qb_v0112n_tests "$OUT/shots-v0112n"
runx v0112t $B/tests/qb_v0112t_tests $B/tests/qb_v0112t_tests "$OUT/shots-v0112t"
runx v0112p $B/tests/qb_v0112p_tests $B/tests/qb_v0112p_tests "$OUT/shots-v0112p"
runx v0112r $B/tests/qb_v0112r_tests $B/tests/qb_v0112r_tests "$OUT/shots-v0112r"
runx v0112b $B/tests/qb_v0112b_tests $B/tests/qb_v0112b_tests "$OUT/shots-v0112b"
runx v0113k $B/tests/qb_v0113k_tests $B/tests/qb_v0113k_tests "$OUT/shots-v0113k"
runx v0113u $B/tests/qb_v0113u_tests $B/tests/qb_v0113u_tests "$OUT/shots-v0113u"
runx v0113c $B/tests/qb_v0113c_tests $B/tests/qb_v0113c_tests "$OUT/shots-v0113c"
runx v0113d $B/tests/qb_v0113d_tests $B/tests/qb_v0113d_tests "$OUT/shots-v0113d"
runx v0113s $B/tests/qb_v0113s_tests $B/tests/qb_v0113s_tests "$OUT/shots-v0113s"
runx v0113n $B/tests/qb_v0113n_tests $B/tests/qb_v0113n_tests "$OUT/shots-v0113n"
runx v0115h $B/tests/qb_v0115h_tests $B/tests/qb_v0115h_tests "$OUT/shots-v0115h"
runx v0116h $B/tests/qb_v0116h_tests $B/tests/qb_v0116h_tests "$OUT/shots-v0116h"
runx v0114b $B/tests/qb_v0114b_tests $B/tests/qb_v0114b_tests "$OUT/shots-v0114b"
runx v0114e $B/tests/qb_v0114e_tests $B/tests/qb_v0114e_tests "$OUT/shots-v0114e"
runx v0114r $B/tests/qb_v0114r_tests $B/tests/qb_v0114r_tests "$OUT/shots-v0114r"
runx v0114c $B/tests/qb_v0114c_tests $B/tests/qb_v0114c_tests "$OUT/shots-v0114c"
runx v0114l $B/tests/qb_v0114l_tests $B/tests/qb_v0114l_tests "$OUT/shots-v0114l"
runx v0115n $B/tests/qb_v0115n_tests $B/tests/qb_v0115n_tests "$OUT/shots-v0115n"
runx v0115j $B/tests/qb_v0115j_tests $B/tests/qb_v0115j_tests "$OUT/shots-v0115j"
runx v0114f $B/tests/qb_v0114f_tests $B/tests/qb_v0114f_tests "$OUT/shots-v0114f"
runx v0114s $B/tests/qb_v0114s_tests $B/tests/qb_v0114s_tests "$OUT/shots-v0114s"
runx v0115a $B/tests/qb_v0115a_tests $B/tests/qb_v0115a_tests "$OUT/shots-v0115a"
runx v0115b $B/tests/qb_v0115b_tests $B/tests/qb_v0115b_tests "$OUT/shots-v0115b"
runx v0115k $B/tests/qb_v0115k_tests $B/tests/qb_v0115k_tests "$OUT/shots-v0115k"
runx v0115t $B/tests/qb_v0115t_tests $B/tests/qb_v0115t_tests "$OUT/shots-v0115t"
runx v0116r $B/tests/qb_v0116r_tests $B/tests/qb_v0116r_tests "$OUT/shots-v0116r"
runx v0116s $B/tests/qb_v0116s_tests $B/tests/qb_v0116s_tests "$OUT/shots-v0116s"
runx v0116w $B/tests/qb_v0116w_tests $B/tests/qb_v0116w_tests "$OUT/shots-v0116w"   # 0.116.0: who appears where
runx v0116g $B/tests/qb_v0116g_tests $B/tests/qb_v0116g_tests "$OUT/shots-v0116g"   # 0.116.0: the plot grid
runx v0116t $B/tests/qb_v0116t_tests $B/tests/qb_v0116t_tests "$OUT/shots-v0116t"   # 0.116.0: the story timeline
runx v0116e $B/tests/qb_v0116e_tests $B/tests/qb_v0116e_tests "$OUT/shots-v0116e"   # 0.116.0: the example project
runx v0112g $B/tests/qb_v0112g_tests $B/tests/qb_v0112g_tests "$OUT/shots-v0112g"
runx storyarc $B/tests/qb_storyarc_tests $B/tests/qb_storyarc_tests "$OUT/shots-storyarc"
runx translator $B/tests/qb_translator_tests $B/tests/qb_translator_tests "$OUT/shots-translator"
runx v1100z $B/tests/qb_v1100z_tests $B/tests/qb_v1100z_tests "$OUT/shots-v1100z"
runx v0111i $B/tests/qb_v0111i_tests $B/tests/qb_v0111i_tests "$OUT/shots-v0111i"
runx v0114o $B/tests/qb_v0114o_tests $B/tests/qb_v0114o_tests "$OUT/shots-v0114o"   # 0.114.0: the cleanup of old options and menus
runx v0111b $B/tests/qb_v0111b_tests $B/tests/qb_v0111b_tests "$OUT/shots-v0111b"
runx v0112h $B/tests/qb_v0112h_tests $B/tests/qb_v0112h_tests "$OUT/shots-v0112h"
runx v0111f $B/tests/qb_v0111f_tests $B/tests/qb_v0111f_tests "$OUT/shots-v0111f"
runx v0106b $B/tests/qb_v0106b_tests $B/tests/qb_v0106b_tests "$OUT/shots-v0106b"
runx v0106w $B/tests/qb_v0106w_tests $B/tests/qb_v0106w_tests "$OUT/shots-v0106w"
# 0.108.0: v0106c here too (its real-model checks are SKIP lines without the models of tools/real-model-checks.sh; the
# loudness checks of item 331 run without them)
runx v0106c $B/tests/qb_v0106c_tests $B/tests/qb_v0106c_tests "$OUT/shots-v0106c"
runx notesplain $B/tests/qb_notesplain_tests $B/tests/qb_notesplain_tests "$OUT/shots-notesplain"
runx mmoverview $B/tests/qb_mmoverview_tests $B/tests/qb_mmoverview_tests "$OUT/shots-mmoverview"
runx mmfmt $B/tests/qb_mmfmt_tests $B/tests/qb_mmfmt_tests "$OUT/shots-mmfmt"
runx audit1 $B/tests/qb_audit1_tests $B/tests/qb_audit1_tests "$OUT/shots-audit1"
runx fuzz $B/tests/qb_fuzz_tests $B/tests/qb_fuzz_tests "$OUT/shots-fuzz"
runx w2 $B/tests/qb_w2_tests $B/tests/qb_w2_tests "$OUT/shots-w2"
runx w3 $B/tests/qb_w3_tests $B/tests/qb_w3_tests "$OUT/shots-w3"
# w4 (the Windows portable program, shown on Linux with QB_TEST_PORTABLE) is not run on Linux since 0.108.0 (the user,
# 2026-12-17: Linux only; Windows is checked again when it is called)
runx w4c $B/tests/qb_w4c_tests $B/tests/qb_w4c_tests "$OUT/shots-w4c"
# the security watch (2026-11-21): offline, Python only (its network is made up inside the suite)
run secwatch python3 -I tests/security_watch_tests.py
# the dependency packs of the Linux build (0.93.0): offline, Python only
run deps python3 -I tests/deps_packs_tests.py
# the version line per system (0.93.0): offline, Python only
run verlines python3 -I tests/version_lines_tests.py
# the official add-ons' entries with a folder and the translator's own packaging (0.93.1): offline, Python only
run addonentry python3 -I tests/addon_entry_tests.py
# the system test on GitHub in shards and its harness for Windows (0.99.0): offline, Python only
run stshard python3 -I tests/system_test_tests.py
# the release models-5 (handwriting model, word lists, speech models, catalog) and its workflow (0.99.0): offline, Python only
run models5 python3 -I tests/models5_tests.py
# the release models-6 (the style clips of Read Aloud) and its workflow (0.100.0): offline, Python only
run models6 python3 -I tests/models6_tests.py
# the release models-8 (the project's copy of the model Hy-MT3 7B small) and its workflow (0.110.0): offline, Python only
run models8 python3 -I tests/models8_tests.py
# the Translation Helper audit (0.100.0): message sets of the translation files, manifest texts, engine source: offline, Python only
run v0100q python3 -I tests/v0100q_tests.py
# the sync server's install script, its release file and the download page's card (1.0, item 165): offline, Python only
run syncserver python3 -I tests/sync_server_tests.py
# RELEASE_HANDOVER.md's script on a small history of its own, the entry files and the release workflows (0.108.0, item
# 367): offline, Python only
run handover python3 -I tests/release_handover_tests.py
# which tests still have to run before a release (tools/release-gate.py, 2026-12-23): offline, Python only
run relgate python3 -I tests/release_gate_tests.py
# the names of the release's files (0.116.0): the scripts, the release workflow, the download page, the update file: offline, Python only
run v0116u python3 -I tests/file_names_tests.py
runx ls2 $B/tests/qb_ls2_tests $B/tests/qb_ls2_tests "$OUT/shots-ls2"
# a suite that was asked for and is not there at all (a name mistyped in QB_SUITES)
for n in $SELECTED; do
    [[ " $RAN $MISSING " == *" $n "* ]] || MISSING="$MISSING $n"
done
if [ -n "$FAILED$MISSING" ]; then
    [ -n "$FAILED" ] && echo "failed:$FAILED"
    [ -n "$MISSING" ] && echo "not built:$MISSING"
    exit 1
fi
echo "all suites passed"
exit 0
