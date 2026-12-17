# Windows separation — 2026-12-17

Source: https://github.com/Shelin-boop/Quillbinder_Collection/commit/18216578f092a197d4f65c881e2d075d1a483730 (all/0.108.0, RC9). The dedicated windows/main branch at 2ddf1230761e9028d94056ba681094317dc72ff0 contains older 0.107.0 code; RC9 was chosen for the latest shared application changes, not because it passed Windows testing.

The import script reads the public source at the pinned commit, checks the tree and resource references, excludes the old agent rules, dev notes, all existing workflows, Android-only directories and Linux packaging/orchestration, and keeps Windows packaging, shared C++/Qt sources, all add-ons, engines, translations, test fixtures, license and public signature key. A Windows-only CMake guard prevents accidental non-Windows builds. No upstream Git history is imported.

Known limits: no successful Windows build or tests have been established. Shared code still has platform conditionals and some shared scripts support other systems. Windows packaging scripts still have inherited assumptions (including pack/release configuration); no release or signing automation is enabled. Existing signed update feed and public distribution references still point to Collection deliberately; decide the production Windows update channel before distribution. The full-installer architecture is not rewritten. Existing application defects may remain.

If automatic bootstrap is unavailable, clone this repository, run python migration/import_snapshot.py using Python 3.12+ and Git from the clean clone, inspect git status, then git add -A; git commit -m "Import Windows RC9 baseline"; git push origin main. No force pushes, source changes or builds are required.

Repository security: mirror the Collection default branch ruleset (block deletion and non-fast-forward updates), and enable private vulnerability reporting. GitHub administrative settings must be applied by the owner if connector access is read-only for administration. No secrets or release keys should be copied.
