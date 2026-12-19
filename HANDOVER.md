# Handover to Codex — 2026-12-18

## Active reference • 2026-12-19

Owner approved Linux v0.109.1-rc10, commit `3db4394f1d17fc91aebef319b328b80e3aa38207`. Verified published RELEASE_HANDOVER.md SHA-256 `1ac02faa648220a6807591af79567cd511711852ccc0c198804eec1f81ca67f0`. Windows remains 0.109.0 RC10 on its independent patch line. Use windows/rc9-integration from 1ca7281. The earlier references and campaign results below are historical.

Active step 6. Verify retained per-occurrence quick search (v0109a and existing suites), immediate speech requeue, -1 dBFS peak limiting, pause/resume and old volume preferences (v0100c, v0990n), dense and long Draft zoom (storyarc), German resources, layout and setup. Then reconcile the 46 prior regression findings and 16 system skips. Keep installer, real-device and peer evidence separate. No release, signing or main merge.

Repository: Shelin-boop/Quillbinder_Windows. Branch: windows/rc9-integration. Start from latest branch HEAD, not main. Owner approved Linux v0.109.0-rc10 at 3ec6b3813086114c890f142419c44af14f9137a4. Follow the RC10 register in PLANS.md. No further baseline, merge, signing or release is authorized.

[Windows RC10 verification](WINDOWS_RC10_INTEGRATION.md) records the current candidate, installer digests, test results and unresolved gates. Search, Read Aloud volume, Story Arc navigation and large imports have native focused coverage. The complete campaign remains red. See the current PLANS.md register before starting another run.

## Historical RC9 notes
- Run 50110826850 passed selected suites only.
- Run 50225280805 full regression failed: 138 suites, 23 reported failures, exploratory failure accounting needs verification. Build and 57 program/setup/layout checks passed. Full artifact triage outstanding. See WINDOWS_RC9_TEST_FINDINGS.md.
- Commit 66c48ec346efaa252704dc231a31965e5fe6ee2b restored independent system/usability workflow with 12 shards. Run 50268899615 failed at case selection; native compilation succeeded in inspected jobs. No system acceptance established.
- Commit 1dbcffabe2992106b646c9a7b3d1caf76c53c222 normalizes CRLF in shard selection. Follow-up run 50274891897 was in progress at handover. Inspect latest status and all job evidence before any duplicate run.
- Existing Windows launcher packaging/windows/win-run-crashsafe.sh and system stage packaging/windows/win-ci.sh are available. Review tools/system-test-shard.py and system-test harness coverage; do not assume restored workflow is sufficient.
- Current cloud environment is Debian; Windows CI required. Confirm ability to access Actions logs/artifacts and submit changes; request only genuinely missing permissions. Existing ChatGPT hourly monitoring is read-only and does not continue development.
- No product fixes authorized in this phase. Next action: complete PLANS.md steps 1–4, then stop at owner baseline gate. Keep persistent status in repository. Prior chat requirements are summarized here and in AGENTS.md; existing repository acceptance documents remain authoritative. Any conflict or missing requirement must be surfaced, not silently waived.
