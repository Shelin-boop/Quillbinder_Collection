#!/bin/bash
# Builds libqbvoice, the engine of Read Aloud's small voices (0.102.0, item 199; engines/qbvoice, Rust over the crate ptts), and
# collects its licenses.
#
#   tools/build-qbvoice.sh linux [<out>]      (default <out>: build/qbvoice)
#   tools/build-qbvoice.sh windows [<out>]    qbvoice.dll and qbvoice-avx2.dll (MSVC; run where cl.exe's link.exe is found)
#   tools/build-qbvoice.sh android <abi> [<out>]  libqbvoice.so for arm64-v8a or x86_64 (cargo-ndk; ANDROID_NDK_ROOT; Android 0.106.0)
#
# <out>/lib/libqbvoice.so.1 (Windows: qbvoice.dll) runs on every processor with SSE4.2 (x86-64-v2), <out>/lib/libqbvoice-avx2.so.1
# (Windows: qbvoice-avx2.dll) on those with AVX2 (x86-64-v3, faster: the program takes it where it can); <out>/licenses/THIRD-PARTY-qbvoice.txt holds the license of every crate in
# the library (cargo-about, engines/qbvoice/about.toml: a crate under a license that is not on its list stops the build),
# <out>/version.txt the version line. The toolchain is the one engines/qbvoice/rust-toolchain.toml names (rustup installs it); every
# crate's version is pinned by engines/qbvoice/Cargo.lock (--locked). Prints a few summary lines; on a failure the last lines of its log.
# Windows (its 0.104.0): MSVC's environment as tools/build-qbwan.sh makes it (VSDIR, vcvars64.bat; MSVC's linker by name; LIB's
# folders as -L native= flags, which also carry the processor level, since cargo's encoded flags win over RUSTFLAGS). Android (its
# 0.106.0): one library per ABI, built with cargo-ndk for API 28 as tools/build-qbwan.sh builds libqbwan (no second build for
# AVX2: a tablet's processor is an ARM one, and the emulator's x86_64 build is for the tests).
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYS=${1:?linux}
ABI=""
if [ "$SYS" = android ]; then
    ABI=${2:?the Android ABI: arm64-v8a or x86_64}
    shift
fi
OUT=${2:-$ROOT/build/qbvoice}
mkdir -p "$OUT/lib" "$OUT/licenses" && OUT=$(cd "$OUT" && pwd)
W=$ROOT/engines/qbvoice
LOG=$OUT/build.log
: > "$LOG"
ABOUT_VERSION=0.9.3
NDK_TOOL_VERSION=4.1.2
fail() { echo "build-qbvoice: $*" >&2; tail -n 30 "$LOG" >&2; exit 1; }
case "$SYS" in linux|windows|android) ;; *) fail "unknown system $SYS" ;; esac
export PATH="$HOME/.cargo/bin:$PATH"
command -v rustup > /dev/null || fail "rustup is missing (https://rustup.rs)"
cd "$W" || exit 1
rustup show active-toolchain >> "$LOG" 2>&1 || fail "the toolchain of rust-toolchain.toml could not be installed"
echo "toolchain: $(rustc --version)"
ENC=""
us=$'\x1f'   # (cargo's separator of encoded flags)
if [ "$SYS" = windows ]; then
    # MSVC's INCLUDE, LIB and LIBPATH as vcvars64.bat makes them in cmd (Git Bash's own copies do not reach the linker)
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
    # Git Bash's /usr/bin/link stands before MSVC's link.exe in PATH: cargo gets MSVC's linker by name
    cl=$(command -v cl.exe || true)
    [ -n "$cl" ] && [ -f "$(dirname "$cl")/link.exe" ] || fail "MSVC's cl.exe and link.exe are not in PATH (vcvars64.bat first)"
    CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=$(cygpath -w "$(dirname "$cl")/link.exe")
    export CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER
    echo "linker: $CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER" >> "$LOG"
    if [ -n "${LIB:-}" ]; then
        while IFS= read -r d || [ -n "$d" ]; do
            [ -n "$d" ] && ENC="${ENC:+$ENC$us}-L${us}native=$d"
        done < <(printf '%s' "$LIB" | tr ';' '\n')
    fi
    SPECS="x86-64-v2:qbvoice.dll:qbvoice.dll x86-64-v3:qbvoice.dll:qbvoice-avx2.dll"
elif [ "$SYS" = android ]; then
    case "$ABI" in
        arm64-v8a) TRIPLE=aarch64-linux-android ;;
        x86_64) TRIPLE=x86_64-linux-android ;;
        *) fail "unknown ABI $ABI" ;;
    esac
    SPECS=""
else
    SPECS="x86-64-v2:libqbvoice.so:libqbvoice.so.1 x86-64-v3:libqbvoice.so:libqbvoice-avx2.so.1"
fi
cargo fetch --locked >> "$LOG" 2>&1 || fail "cargo could not fetch the crates"
if [ "$SYS" = android ]; then
    rustup target add "$TRIPLE" >> "$LOG" 2>&1 || fail "rustup could not add $TRIPLE"
    cargo ndk --version > /dev/null 2>&1 || cargo install cargo-ndk --version "$NDK_TOOL_VERSION" --locked >> "$LOG" 2>&1 \
        || fail "cargo-ndk could not be installed"
    [ -n "${ANDROID_NDK_ROOT:-}" ] || fail "ANDROID_NDK_ROOT is not set"
    # API 28: the program's lowest Android version (Qt 6.12); 16 KB pages, as every library of the app has them
    ANDROID_NDK_HOME="$ANDROID_NDK_ROOT" RUSTFLAGS="-C link-arg=-Wl,-z,max-page-size=16384" \
        cargo ndk -t "$ABI" -P 28 build --release --locked --lib --target-dir "target/android" >> "$LOG" 2>&1 \
        || fail "the library did not build for $ABI"
    cp "target/android/$TRIPLE/release/libqbvoice.so" "$OUT/lib/libqbvoice.so" || fail "no libqbvoice.so"
    LLVM="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin"
    "$LLVM/llvm-nm" -D --defined-only "$OUT/lib/libqbvoice.so" | grep -q ' qbvoice_get_api$' || fail "libqbvoice.so has no qbvoice_get_api"
    echo "library: $OUT/lib/libqbvoice.so ($(du -k "$OUT/lib/libqbvoice.so" | cut -f1) KiB)"
fi
for spec in $SPECS; do
    IFS=: read -r cpu built file <<< "$spec"
    # (a folder of its own per processor: the same files are built twice; the flags in place of any "native" of a configuration)
    if [ "$SYS" = windows ]; then
        CARGO_ENCODED_RUSTFLAGS="${ENC:+$ENC$us}-C${us}target-cpu=$cpu" cargo build --release --locked --lib --target-dir "target/$cpu" >> "$LOG" 2>&1 \
            || fail "the library did not build for $cpu"
    else
        RUSTFLAGS="-C target-cpu=$cpu" cargo build --release --locked --lib --target-dir "target/$cpu" >> "$LOG" 2>&1 || fail "the library did not build for $cpu"
    fi
    cp "target/$cpu/release/$built" "$OUT/lib/$file" || fail "no $file"
    if [ "$SYS" = windows ]; then
        # (the export's name stands in the DLL's export table)
        grep -a -q 'qbvoice_get_api' "$OUT/lib/$file" || fail "$file has no qbvoice_get_api"
    else
        nm -D --defined-only "$OUT/lib/$file" | grep -q ' qbvoice_get_api$' || fail "$file has no qbvoice_get_api"
    fi
    echo "library: $OUT/lib/$file ($(du -k "$OUT/lib/$file" | cut -f1) KiB)"
done
cargo about --version 2>/dev/null | grep -q "$ABOUT_VERSION" \
    || cargo install cargo-about --version "$ABOUT_VERSION" --locked --features cli >> "$LOG" 2>&1 \
    || fail "cargo-about could not be installed"
cargo about generate --offline --fail about.hbs -o "$OUT/licenses/THIRD-PARTY-qbvoice.txt" >> "$LOG" 2>&1 \
    || fail "a crate of the library has a license that is not on the list of engines/qbvoice/about.toml (or none could be read)"
cp LICENSE-pocket-tts.txt "$OUT/licenses/"
crates=$(grep -E '^[A-Za-z].*: [0-9]+ crate\(s\)$' "$OUT/licenses/THIRD-PARTY-qbvoice.txt" | awk -F': ' '{n += $NF + 0} END {print n}')
echo "licenses: $(grep -c '^Used by: ' "$OUT/licenses/THIRD-PARTY-qbvoice.txt") license texts for $crates crates"
version=$(tr -d '\r' < Cargo.toml | sed -n 's/^version = "\(.*\)"/\1/p' | head -1)
ptts=$(tr -d '\r' < Cargo.lock | grep -A1 '^name = "ptts"$' | sed -n 's/^version = "\(.*\)"/\1/p')
echo "qbvoice $version (ptts $ptts, $(rustc --version | cut -d' ' -f1-2))" > "$OUT/version.txt"
echo "version: $(cat "$OUT/version.txt")"
