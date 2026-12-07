#!/bin/bash
# Builds libqbwan, the WAN library of Live Sync over the internet (1.0, item 164; engines/qbwan, Rust over iroh 1.x), and
# collects its licenses.
#
#   tools/build-qbwan.sh linux [<out>]               libqbwan.so (default <out>: build/qbwan)
#   tools/build-qbwan.sh windows [<out>]             qbwan.dll (MSVC; run where cl.exe's link.exe is found)
#   tools/build-qbwan.sh android <abi> [<out>]       libqbwan.so for arm64-v8a or x86_64 (cargo-ndk; ANDROID_NDK_ROOT)
#   QB_QBWAN_TESTRELAY=1 ...                         also the test relay of the checks, for the machine that builds
#
# <out>/lib holds the library, <out>/bin the test relay, <out>/licenses/THIRD-PARTY-qbwan.txt the license of every crate in
# the library (cargo-about, engines/qbwan/about.toml: a crate under a license that is not on its list stops the build),
# <out>/version.txt the library's own version line. The toolchain is the one engines/qbwan/rust-toolchain.toml names
# (rustup installs it); cargo-about and cargo-ndk are installed into ~/.cargo/bin when they are missing (pinned versions).
# Every crate's version is pinned by engines/qbwan/Cargo.lock (--locked). Prints a few summary lines; on a failure the last
# lines of its log.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYS=${1:?linux, windows or android}
shift
ABI=""
if [ "$SYS" = android ]; then
    ABI=${1:?the Android ABI: arm64-v8a or x86_64}
    shift
fi
OUT=${1:-$ROOT/build/qbwan}
mkdir -p "$OUT" && OUT=$(cd "$OUT" && pwd)
W=$ROOT/engines/qbwan
LOG=$OUT/build.log
: > "$LOG"
ABOUT_VERSION=0.9.3
NDK_TOOL_VERSION=4.1.2
fail() { echo "build-qbwan: $*" >&2; tail -n 30 "$LOG" >&2; exit 1; }
export PATH="$HOME/.cargo/bin:$PATH"
command -v rustup > /dev/null || fail "rustup is missing (https://rustup.rs)"
cd "$W" || exit 1
# the pinned toolchain (rust-toolchain.toml), installed by rustup at its first use
rustup show active-toolchain >> "$LOG" 2>&1 || fail "the toolchain of rust-toolchain.toml could not be installed"
echo "toolchain: $(rustc --version)"

# (LIBFILE: the library's file name; LIB is MSVC's list of library folders on Windows)
case "$SYS" in
    linux) TRIPLE=x86_64-unknown-linux-gnu; LIBFILE=libqbwan.so ;;
    windows) TRIPLE=x86_64-pc-windows-msvc; LIBFILE=qbwan.dll ;;
    android)
        case "$ABI" in
            arm64-v8a) TRIPLE=aarch64-linux-android ;;
            x86_64) TRIPLE=x86_64-linux-android ;;
            *) fail "unknown ABI $ABI" ;;
        esac
        LIBFILE=libqbwan.so ;;
    *) fail "unknown system $SYS" ;;
esac

if [ "$SYS" = windows ]; then
    # MSVC's INCLUDE, LIB and LIBPATH, as vcvars64.bat (VSDIR, the workflow's "Find Visual Studio") makes them in cmd: Git
    # Bash's own copies did not reach the linker (run of d3b959e: "cannot open input file 'kernel32.lib'"; win-ffmpeg.sh met
    # the same with an empty $LIB)
    if [ -n "${VSDIR:-}" ] && [ -f "$(cygpath -u "$VSDIR")/VC/Auxiliary/Build/vcvars64.bat" ]; then
        vcdir=$(mktemp -d)
        printf '@call "%s\\VC\\Auxiliary\\Build\\vcvars64.bat" > nul 2>&1\r\n@set\r\n' "$(cygpath -w "$VSDIR")" > "$vcdir/vcenv.bat"
        cmd.exe //d //c "$(cygpath -w "$vcdir/vcenv.bat")" > "$vcdir/vcenv.txt" 2> /dev/null || true
        for v in INCLUDE LIB LIBPATH; do
            val=$(grep -ai "^$v=" "$vcdir/vcenv.txt" | head -1 | cut -d= -f2- | tr -d '\r')
            [ -n "$val" ] && export "$v=$val"
            echo "$v: $(printf '%s' "$val" | tr ';' '\n' | grep -c .) folders (vcvars64.bat)" >> "$LOG"
        done
    else
        echo "VSDIR is not set: MSVC's INCLUDE and LIB as Git Bash has them" >> "$LOG"
    fi
    # Git Bash's /usr/bin/link (coreutils) stands before MSVC's link.exe in PATH: cargo is given MSVC's linker by name (the
    # one beside cl.exe of the environment vcvars64 made), for the library and for the build scripts alike
    cl=$(command -v cl.exe || true)
    [ -n "$cl" ] && [ -f "$(dirname "$cl")/link.exe" ] || fail "MSVC's cl.exe and link.exe are not in PATH (vcvars64.bat first)"
    CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=$(cygpath -w "$(dirname "$cl")/link.exe")
    export CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER
    echo "linker: $CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER" >> "$LOG"
    # ... and LIB's folders once more as the linker's own arguments (/LIBPATH), for the library and the build scripts (the
    # library is built for the machine's own target, without --target, so that the flags reach the build scripts too)
    if [ -n "${LIB:-}" ]; then
        enc=""
        us=$'\x1f'   # (cargo's separator of encoded flags)
        while IFS= read -r d || [ -n "$d" ]; do
            [ -n "$d" ] && enc="${enc:+$enc$us}-L${us}native=$d"
        done < <(printf '%s' "$LIB" | tr ';' '\n')
        export CARGO_ENCODED_RUSTFLAGS="$enc"
    fi
fi
rustup target add "$TRIPLE" >> "$LOG" 2>&1 || fail "rustup could not add $TRIPLE"
cargo fetch --locked >> "$LOG" 2>&1 || fail "cargo could not fetch the crates"
if [ "$SYS" = android ]; then
    cargo ndk --version > /dev/null 2>&1 || cargo install cargo-ndk --version "$NDK_TOOL_VERSION" --locked >> "$LOG" 2>&1 \
        || fail "cargo-ndk could not be installed"
    [ -n "${ANDROID_NDK_ROOT:-}" ] || fail "ANDROID_NDK_ROOT is not set"
    # API 28: the program's minimum Android version (Qt 6.12)
    ANDROID_NDK_HOME="$ANDROID_NDK_ROOT" cargo ndk -t "$ABI" -P 28 build --release --locked -p qbwan >> "$LOG" 2>&1 \
        || fail "the library did not build for $ABI"
elif [ "$SYS" = windows ]; then
    cargo build --release --locked -p qbwan >> "$LOG" 2>&1 || fail "the library did not build"
    BUILT=target/release
else
    cargo build --release --locked -p qbwan --target "$TRIPLE" >> "$LOG" 2>&1 || fail "the library did not build"
fi
mkdir -p "$OUT/lib" "$OUT/bin" "$OUT/licenses"
cp "${BUILT:-target/$TRIPLE/release}/$LIBFILE" "$OUT/lib/" || fail "no $LIBFILE"
echo "library: $OUT/lib/$LIBFILE ($(du -k "$OUT/lib/$LIBFILE" | cut -f1) KiB)"

if [ "${QB_QBWAN_TESTRELAY:-0}" = 1 ]; then
    # the test relay runs on the machine that builds (the emulator reaches it there)
    cargo build --release --locked -p qbwan-testrelay >> "$LOG" 2>&1 || fail "the test relay did not build"
    for f in target/release/qbwan-testrelay target/release/qbwan-testrelay.exe; do
        [ -f "$f" ] && cp "$f" "$OUT/bin/"
    done
    echo "test relay: $(ls "$OUT/bin" | tr '\n' ' ')"
fi

# the licenses of the crates in the library (only the library's crates, for the four systems it is built for)
cargo about --version 2>/dev/null | grep -q "$ABOUT_VERSION" \
    || cargo install cargo-about --version "$ABOUT_VERSION" --locked --features cli >> "$LOG" 2>&1 \
    || fail "cargo-about could not be installed"
cargo about generate --offline --fail -m lib/Cargo.toml about.hbs -o "$OUT/licenses/THIRD-PARTY-qbwan.txt" >> "$LOG" 2>&1 \
    || fail "a crate of the library has a license that is not on the list of engines/qbwan/about.toml (or none could be read)"
crates=$(grep -E '^[A-Za-z].*: [0-9]+ crate\(s\)$' "$OUT/licenses/THIRD-PARTY-qbwan.txt" | awk -F': ' '{n += $NF + 0} END {print n}')
echo "licenses: $(grep -c '^Used by: ' "$OUT/licenses/THIRD-PARTY-qbwan.txt") license texts for $crates crates"
version=$(tr -d '\r' < Cargo.toml | sed -n 's/^version = "\(.*\)"/\1/p' | head -1)
iroh=$(tr -d '\r' < Cargo.lock | grep -A1 '^name = "iroh"$' | sed -n 's/^version = "\(.*\)"/\1/p')
echo "qbwan $version (iroh $iroh, $(rustc --version | cut -d' ' -f1-2))" > "$OUT/version.txt"
echo "version: $(cat "$OUT/version.txt")"
