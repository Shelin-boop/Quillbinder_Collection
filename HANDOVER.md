# Handover to Codex — 2026-12-18

## RC10 feature freeze · 2026-12-20

Windows bug fixes are authorized. Continue fixing and retesting without waiting for additional bug-fix approval. Start with the current section of [PLANS.md](PLANS.md). Earlier restrictions on product fixes are historical.

## Previous RC10 step 2 · 2026-12-20

Start with [PLANS.md](PLANS.md) and the [verification record](WINDOWS_RC10_INTEGRATION.md). Native runs 50574064357 and 50586004681 passed. The synthetic desktop exchange preserved manuscript text and formatting but daily counters reset. External playback, installed encryption, peer and human evidence are outstanding. Earlier campaign notes below are historical.

## Combined Text performance • verified 2026-12-19 15:53 UTC

[Windows development run 50504497271](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50504497271) at f82251b84f0771091f82b061063ba602bf9bd244 passed, including independent archive verification and static readiness 50504497252. [Installer ZIP](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50504497271/artifacts/17317666168) expires December 26. Setup EXE SHA-256 c5c8c2ea65a01af3036194b157ea07e5531e3205bbc341dbab8c01f899d8102d.

- Synthetic 150 documents, 134,250 words on the Windows runner. First opening 10,771 ms, return from Single after an edit 87 ms. One measurement. Initial assembly remains expensive.
- Each pane can retain one group of 32–256 editors up to two million UTF-16 units for 60 seconds. Existing documents only. No disk cache. Encrypted projects and active vaults bypass reuse. Verified shared edits, undo/redo, order mismatch, lock, project detach and vault bypass.
- 737 focused checks passed across ten suites, one optional real voice skip. Import 17 and independent recovery 72 passed. Run 50501590624 had passed those focused checks but lacked unzip for reporting. The audit now reads timings via Python. No active build remains. Prior release restrictions and external verification requirements still apply.

## Active reference • 2026-12-19

Owner approved Linux v0.109.1-rc10, commit `3db4394f1d17fc91aebef319b328b80e3aa38207`. Verified published RELEASE_HANDOVER.md SHA-256 `1ac02faa648220a6807591af79567cd511711852ccc0c198804eec1f81ca67f0`. Windows remains 0.109.0 RC10 on its independent patch line. Use windows/rc9-integration from 1ca7281. The earlier references and campaign results below are historical.

## Previous Windows development build • 2026-12-19 12:39 UTC

[Native build 50485884444](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444) passed after 26 minutes at a01f070aba29ceb36ee6d0fc5ac4e7c136f0c3ad. Static readiness 50485884448 passed. No application source changes since 652dae8. Step 6 remains open for external verification.

- [Development archive](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444/artifacts/17310365516) contains results/Quillbinder-0.109.0-full-windows-x64-setup.exe, 83,933,608 bytes. SHA-256 af2ea0552133a3cd2f53d01a43782eff4cad506118cb90857ba129f4c1eae819. A separate Windows runner downloaded the artifact and verified the same digest, setup records, ten suite logs and offline full-file update offer. This test artifact expires December 26. No distribution or signing authorization.
- 726 passing checks across ten focused suites, no failures. The offline first-start privacy notice now ran. One optional real-voice check in v0100c needs the Qwen model and reference audio. Program 35, setup 17, layout 11, import 17 and recovery 72 passed separately. The complete system campaign from the previous baseline is historical evidence only.
- [Synthetic exchange kit](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50485884444/artifacts/17309627556) passed the Windows read, edit and reopen checks on the Linux fixture. Pending work requires the matching Linux desktop or prebuilt probe for the return leg, separate peer and real-audio resources, installed encryption and human acceptance. Use tests/interop/README.md. No Linux build was triggered. No active build remains.

### Earlier verification notes

Active step 6. Verify retained per-occurrence quick search (v0109a and existing suites), immediate speech requeue, -1 dBFS peak limiting, pause/resume and old volume preferences (v0100c, v0990n), dense and long Draft zoom (storyarc), German resources, layout and setup. Then reconcile the 46 prior regression findings and 16 system skips. Keep installer, real-device and peer evidence separate. No release, signing or main merge.

Resume at the latest windows/rc9-integration HEAD. Use the latest build entry above and PLANS.md. No main merge, signing or publishing authorized.

## Prior RC10 campaign

[Windows RC10 verification](WINDOWS_RC10_INTEGRATION.md) records the current candidate, installer digests, test results and unresolved gates. Search, Read Aloud volume, Story Arc navigation and large imports have native focused coverage. The complete campaign remains red. See the current PLANS.md register before starting another run.

## Historical RC9 notes
- Run 50110826850 passed selected suites only.
- Run 50225280805 full regression failed: 138 suites, 23 reported failures, exploratory failure accounting needs verification. Build and 57 program/setup/layout checks passed. Full artifact triage outstanding. See WINDOWS_RC9_TEST_FINDINGS.md.
- Commit 66c48ec346efaa252704dc231a31965e5fe6ee2b restored independent system/usability workflow with 12 shards. Run 50268899615 failed at case selection; native compilation succeeded in inspected jobs. No system acceptance established.
- Commit 1dbcffabe2992106b646c9a7b3d1caf76c53c222 normalizes CRLF in shard selection. Follow-up run 50274891897 was in progress at handover. Inspect latest status and all job evidence before any duplicate run.
- Existing Windows launcher packaging/windows/win-run-crashsafe.sh and system stage packaging/windows/win-ci.sh are available. Review tools/system-test-shard.py and system-test harness coverage; do not assume restored workflow is sufficient.
- Current cloud environment is Debian; Windows CI required. Confirm ability to access Actions logs/artifacts and submit changes; request only genuinely missing permissions. Existing ChatGPT hourly monitoring is read-only and does not continue development.
- No product fixes authorized in this phase. Next action: complete PLANS.md steps 1–4, then stop at owner baseline gate. Keep persistent status in repository. Prior chat requirements are summarized here and in AGENTS.md; existing repository acceptance documents remain authoritative. Any conflict or missing requirement must be surfaced, not silently waived.
