#!/bin/bash
# Builds libqbvoice, the engine of Read Aloud's small voices (0.102.0, item 199; engines/qbvoice, Rust over the crate ptts), and
# collects its licenses.
#
#   tools/build-qbvoice.sh linux [<out>]      (default <out>: build/qbvoice)
#
# <out>/lib/libqbvoice.so.1 runs on every processor with SSE4.2 (x86-64-v2), <out>/lib/libqbvoice-avx2.so.1 on those with AVX2
# (x86-64-v3, faster: the program takes it where it can); <out>/licenses/THIRD-PARTY-qbvoice.txt holds the license of every crate in
# the library (cargo-about, engines/qbvoice/about.toml: a crate under a license that is not on its list stops the build),
# <out>/version.txt the version line. The toolchain is the one engines/qbvoice/rust-toolchain.toml names (rustup installs it); every
# crate's version is pinned by engines/qbvoice/Cargo.lock (--locked). Prints a few summary lines; on a failure the last lines of its log.
# Windows and Android: their own phase of 0.102.0.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SYS=${1:?linux}
OUT=${2:-$ROOT/build/qbvoice}
mkdir -p "$OUT/lib" "$OUT/licenses" && OUT=$(cd "$OUT" && pwd)
W=$ROOT/engines/qbvoice
LOG=$OUT/build.log
: > "$LOG"
ABOUT_VERSION=0.9.3
fail() { echo "build-qbvoice: $*" >&2; tail -n 30 "$LOG" >&2; exit 1; }
[ "$SYS" = linux ] || fail "unknown system $SYS"
export PATH="$HOME/.cargo/bin:$PATH"
command -v rustup > /dev/null || fail "rustup is missing (https://rustup.rs)"
cd "$W" || exit 1
rustup show active-toolchain >> "$LOG" 2>&1 || fail "the toolchain of rust-toolchain.toml could not be installed"
echo "toolchain: $(rustc --version)"
cargo fetch --locked >> "$LOG" 2>&1 || fail "cargo could not fetch the crates"
for spec in "x86-64-v2 libqbvoice.so.1" "x86-64-v3 libqbvoice-avx2.so.1"; do
    cpu=${spec% *} file=${spec#* }
    # (a folder of its own per processor: the same files are built twice; RUSTFLAGS in place of any "native" of a configuration)
    RUSTFLAGS="-C target-cpu=$cpu" cargo build --release --locked --lib --target-dir "target/$cpu" >> "$LOG" 2>&1 || fail "the library did not build for $cpu"
    cp "target/$cpu/release/libqbvoice.so" "$OUT/lib/$file" || fail "no $file"
    nm -D --defined-only "$OUT/lib/$file" | grep -q ' qbvoice_get_api$' || fail "$file has no qbvoice_get_api"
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
version=$(sed -n 's/^version = "\(.*\)"/\1/p' Cargo.toml | head -1)
ptts=$(grep -A1 '^name = "ptts"$' Cargo.lock | sed -n 's/^version = "\(.*\)"/\1/p')
echo "qbvoice $version (ptts $ptts, $(rustc --version | cut -d' ' -f1-2))" > "$OUT/version.txt"
echo "version: $(cat "$OUT/version.txt")"
