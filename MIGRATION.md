# Windows 0.109.0

Back up projects before upgrading. Close Quillbinder and run the full Windows installer. Users of 0.109.0 test builds need to install the final version manually because update offers compare version numbers. Keep the original backup until you have opened your projects and checked the result.

The Windows release uses the [0.109.1 RC10 reference](https://github.com/Shelin-boop/Quillbinder_Collection/commit/3db4394f1d17fc91aebef319b328b80e3aa38207). See [Windows verification](WINDOWS_RC10_INTEGRATION.md) for test scope and limitations.

## Original Windows separation — 2026-12-17

Source: https://github.com/Shelin-boop/Quillbinder_Collection/commit/18216578f092a197d4f65c881e2d075d1a483730 (all/0.108.0, RC9). The dedicated windows/main branch at 2ddf1230761e9028d94056ba681094317dc72ff0 contains older 0.107.0 code; RC9 was chosen for the latest shared application changes, not because it passed Windows testing.

The import script reads the public source at the pinned commit, checks the tree and resource references, excludes the old agent rules, dev notes, all existing workflows, Android-only directories and Linux packaging/orchestration, and keeps Windows packaging, shared C++/Qt sources, all add-ons, engines, translations, test fixtures, license and public signature key. A Windows-only CMake guard prevents accidental non-Windows builds. No upstream Git history is imported.

At the time of the initial import, Windows builds and tests had yet to run. Shared code still has platform conditionals and some shared scripts support other systems. Windows packaging scripts still have inherited assumptions (including pack/release configuration); no release or signing automation is enabled. Existing signed update feed and public distribution references still point to Collection deliberately; decide the production Windows update channel before distribution. The full-installer architecture is not rewritten. Existing application defects may remain.

## Import verification

The one-time import succeeded: [run 50025498000](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50025498000), commit ded131a30880dfded417accbd46c49635306eb23. The runner validated Windows and translation resource references before copying 3,974 upstream files. Independent recursive Git-tree comparison found 3,968 byte- and mode-identical files, six adapted source files, and 222 intentionally omitted upstream files. CLAUDE.md is newly authored rather than inherited. No application was built or tested. The bootstrap workflow is removed after this verification; the import script is retained for reproducibility and refuses to run on a populated repository.

Repository security: mirror the Collection default branch ruleset (block deletion and non-fast-forward updates), and enable private vulnerability reporting. GitHub administrative settings must be applied by the owner if connector access is read-only for administration. No secrets or release keys should be copied.

## Repository settings still to configure

Collection is public, with issues and discussions enabled and projects/wiki disabled. Windows is public with issues enabled, projects/wiki enabled, discussions disabled. The Collection ruleset 'protect main' blocks deletion and non-fast-forward changes on the default branch. The Windows repository has no ruleset as of migration. The connector does not expose administrative writes: configure these in GitHub Settings before routine development, including private vulnerability reporting. No admin credentials or tokens were copied.
