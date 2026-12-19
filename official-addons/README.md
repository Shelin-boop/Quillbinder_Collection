# Official add-ons: the pinned entries

One file per add-on on the official list (`docs/official-addons.md`): which source (repository and commit) the
project's workflow builds for Quillbinder for Android's tablets, and how. The workflow "Official add-on for Android"
(`.github/workflows/addon-release-android.yml`) reads it with `tools/addon-entry.py`. Since Android 0.109.0 this line's
entries describe the Android build alone, at their top; the Linux and Windows builds of an add-on are described in
their own lines (an entry here with a `windows` or `android` block, the former form, is refused):

- `id`, `name`, `version`: must match the add-on's own `manifest.json`;
- `repository`, `commit`: the reviewed source, a full commit id (a new version is a new review and a new commit here);
- `folder` (0.93.1, optional): the add-on's folder inside that repository when it is not the repository's top (the
  project's own Translation Helper: `addons/translation-proofreading/source` of Quillbinder's repository).
  Every path of the entry is then inside that folder, its commands run there, and the source archive on the release
  holds that folder only;
- `author`, `license`, `reviewed` (the date of the review), `summary`: for the release text;
- `nonCommercialData`: data the add-on can download whose license allows non-commercial use only (the release text
  names each, with the sentence the rules ask for);
- `build`: the folders kept between runs (`cachePaths`, renewed when a file of `cacheKeyFiles` changes) and the
  commands that fill them (`setup`), test data if any (`testData`: `downloads`, several releases of the add-on's
  repository, each with `patterns` for some of its files; their files in one folder, given to the checks in
  `variable`), the commands that build and package (`steps`), the libraries built from source whose exact commits the
  release names (`dependencySources`), and the libraries of the NDK's toolchain linked into the add-on
  (`toolchainLibraries`: `name`, `source`). The commands run on Ubuntu with `QT_DIR` (Qt for Android, arm64),
  `QT_HOST_DIR` (Qt for the build machine), `ANDROID_SDK_ROOT`, `ANDROID_NDK_ROOT` (the NDK of `QB_NDK` in the
  workflow), `OUT` and `SHOTS`; the package goes to `$OUT`. A build names no Ubuntu packages, system libraries or
  Microsoft redistributables.

The package must name `"platform": "android-arm64"` and the runtime of Quillbinder for Android (`APP_RUNTIME` in
`CMakeLists.txt`, `android-qt6.12-r2` since Android 0.93.0), need 0.91.3 or later, and its libraries may need only
Android's own, the C++ library and Qt's; its release is `addon-<id>-<version>-android` (the package check needs
`READELF`, the NDK's `llvm-readelf`).

These files are written by the project, not by the add-on's author: the commands in them run in the build job, which
has no signing key.
