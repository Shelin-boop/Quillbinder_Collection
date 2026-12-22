kind: changed
areas: other
files: .github/workflows/android.yml, .github/workflows/android-system-test.yml, .github/workflows/release-android.yml, tools/ci-branch.sh, packaging/android/android-system-test.sh, packaging/android/android-ci.sh
suites: relgate
state: finished

The raw output of the Android build and test runs no longer appears as pre-releases on the public Releases page: it goes to the branches ci/android-ci, ci/android-suites, ci/android-st and ci/android-wan, and the APK of a build is a file of its run, which the release fetches. The tablet that hosts the Live Sync test over the internet puts its join code on ci/wan-peer, where the Linux program's side of that test has looked for it since Linux 0.109.0.
