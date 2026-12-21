# Windows build preparation and handover

This preparation does not approve any Linux commit or start a Windows application build. The Windows line (windows/main of Quillbinder_Collection since 2026-12-21) can be developed, tested and maintained autonomously; the Linux and Android lines remain read-only from here. Releases: .github/workflows/release-windows.yml, started by hand on windows/main. No automatic application build or release on push.

## What is prepared

- `tools/windows-readiness.py`: read-only exact-commit Linux delta report, classifying changes into excluded platform/legacy, Windows-owned or diverged manual review, already matching, and candidate for review. No automatic merge/copy/deletion. Static suite and QRC resource checks; classification self-test. Use `python tools/windows-readiness.py --linux-sha <40-character Linux SHA> --output readiness.json` from the Windows checkout.
- `Windows readiness (static only)` workflow: lightweight source inventory; optional manual read-only comparison. Ubuntu here is only a utility runner, not a Linux Quillbinder build.
- `Windows development build (manual only)` workflow: Windows Server 2025, pinned existing setup recipes and actions, Qt and dependency caches, inherited suites, one build runner. An Ubuntu utility job collects test fonts only. No signing, release, write token, cross-platform build, or automatic trigger.
- `tools/windows-dev-build.sh`: fail the job if the inherited runner records a failed or incomplete build even though its process exits zero. Explicit focused suite selection or all inherited suites. A pass here is **development evidence only**, not a compatibility-approved release.
- Existing dependency-pack downloads may read Collection's pinned SHA-256 assets. The Windows pack upload branch is restricted to the Windows repository. The Hunspell recipe includes the hash of win-deps-pack.sh, so this safety modification can invalidate an old Hunspell cache/pin; the workflow has the existing vcpkg fallback. Do not weaken hashes to reuse it.

## Initial gap review

At 2026-12-17, the visible Linux development branch was 3d79ec62f61c0587bcdfb7f85aba8b5466635e49. Its latest visible Linux build failed. This revision is **not** approved for import. Tree comparison with 18216578f092a197d4f65c881e2d075d1a483730 identifies 402 changed paths, mostly localization/resource/add-on changes; 15 src and seven tests paths. No named Story Arc Analyzer implementation identified. Reconcile with the completed reference before porting.

Static scan: 142 declared CMake test executables; 126 regular, 11 exploratory and five unlisted by the inherited Windows runner. The unlisted executables include crashsafe, lsx, mobile, mobile_fit, v0100d; review platform applicability, independent system runners and actual configured targets rather than assuming they are missing. Exploratory suites must be reviewed and applicable failures resolved. Suite count is not coverage of the functional inventory.

## Once Linux is complete

1. Pin the completed Linux commit and evidence, run the delta tool, review changes against the functional inventory and EN/DE scope. Port shared code and relevant tests selectively, preserving Windows-owned config and project mandates. No automatic upstream merge.
2. Run focused build/tests first for known search crash, dictionary handling, localization and other changed functions. Review inherited exploratory/unlisted tests and map UI/system acceptance to every author function.
3. Review packaging/update behavior; produce one full installer, with independent signed full-file updates and no inherited partial distribution. The existing development scripts still produce older package variants internally.
4. Implement a release-candidate test pipeline that uses the actual installed production candidate, splits independent tests across workers without compiling the application on each worker, records coverage and usability evidence, verifies both-direction Linux interoperability, and retains artifacts for retries. Current manual development workflow intentionally does not claim that gate. Use the existing cached dependency recipes; split build artifacts only after verifying relocatability, security and runtime dependencies.
5. Approve only after FUNCTIONAL_ACCEPTANCE.md and QUALITY_AND_TESTING.md are satisfied; retain logs and exact revisions. Human usability judgments and actual Windows runtime tests are still required.

Initial static workflow run [50031051387](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50031051387) passed on 2026-12-17: classifier self-test, 142 declared test executables (126 regular, 11 exploratory, five unlisted), and 2,152 QRC file references with zero missing. The live read-only Git fetch path and the manual Windows development build have not yet been executed by this workflow; the preliminary Linux delta was independently checked via GitHub tree comparison.

No application build has been started by this preparation. The manual development workflow must be validated on Windows; the static workflow verifies only static tooling.
