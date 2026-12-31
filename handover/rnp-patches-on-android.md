kind: fixed
areas: other
files: packaging/android/android-crypto.sh, packaging/android/android-deps-pack.sh, tools/crypto-patches/*
suites: v0114e, v0990e
state: finished

The encryption library of the Android app is built with the fix of CVE-2026-144690, which the build had left out since 0.102.0 although the notes named it.
