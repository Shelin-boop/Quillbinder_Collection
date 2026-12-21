# Official add-ons: the pinned entries

One file per add-on on the official list (`docs/official-addons.md`): which source (repository and commit) the
project's workflow builds, and how. The workflow "Official add-on" (`.github/workflows/addon-release.yml`) reads it:

- `id`, `name`, `version`: must match the add-on's own `manifest.json`;
- `repository`, `commit`: the reviewed source, a full commit id (a new version is a new review and a new commit here);
- `folder` (0.93.1, optional): the add-on's folder inside that repository when it is not the repository's top (the
  project's own Translation and Proofreading: `addons/translation-proofreading/source` of Quillbinder's repository).
  Every path of the entry is then inside that folder, its commands run there, and the source archive on the release
  holds that folder only;
- `author`, `license`, `reviewed` (the date of the review), `summary`: for the release text;
- `nonCommercialData`: data the add-on can download whose license allows non-commercial use only (the release text
  names each, with the sentence the rules ask for);
- `build`: the Ubuntu packages, the folders kept between runs (`cachePaths`, renewed when a file of `cacheKeyFiles`
  changes) and the commands that fill them (`setup`), the test data (a release of the add-on's repository, or since
  2026-11-15 `downloads`: several releases, each with `patterns` for some of its files; their files in one folder, given
  to the checks in `variable`), the commands that build, check and package (`steps`, run in the add-on's source
  with `QT_DIR`, `OUT` and `SHOTS` set; the package goes to `$OUT`), the system libraries the package carries
  (`systemLibraries`: their Ubuntu source goes onto the release) and the libraries built from source whose exact
  commits the release names (`dependencySources`).
- No `windows` or `android` block (0.108.0): Windows and Android have code bases of their own, and the Linux line's
  tool refuses one.

These files are written by the project, not by the add-on's author: the commands in them run in the build job, which
has no signing key.
