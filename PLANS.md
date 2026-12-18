# Windows release execution plan
Current phase: test campaign, not product fixes.
1. [ ] Inspect regression run 50225280805 full artifacts; classify every failed check as product, test, infrastructure or unresolved. Update WINDOWS_RC9_TEST_FINDINGS.md with severity, reproduction and evidence.
2. [ ] Inventory current functions against FUNCTIONAL_ACCEPTANCE.md and actual code; adapt and expand system/usability tests for Windows, including data loss, recovery, encryption, sync, installation, offline operation, accessibility and realistic author workflows. Document missing/manual coverage. 
3. [ ] Inspect active run 50274891897; verify CRLF selection correction, complete case coverage across 12 shards, no duplicates or omissions, explicit skipped/unanswered/timeout/nonzero exit handling. Fix test infrastructure only and execute full campaign. Preserve artifacts and do not cancel other shards on failure.
4. [ ] Consolidate regression/system/usability findings; identify every unresolved or unexecuted case. Deliver test evidence and prioritized defect list. No product fixes yet.
5. [ ] Owner gate: approve next Linux baseline after owner basic-function check. Integrate only approved changes and fix documented Windows product defects in next build.
6. [ ] Run complete regression, system, usability, security and installation verification on final candidate. Human usability acceptance is separate from automated tests. No unapproved waivers.
7. [ ] Owner acceptance gate; only then prepare/publish/sign release as explicitly authorized.
Use bounded CI iterations, cached builds and independent test shards. Record status, run IDs, elapsed time, ETA if supported by evidence, blockers and next action.

## RC9 campaign register
- Active 1 · Windows 43787aa98fcecc215a5ba575dcc1b98191a9ec88, run 50225280805, artifact 17199177518. Direct archive retrieval denied. Inspect inside Actions using source locations and counts only.
- Active 3 · 50274891897 at 1dbcffa, 12 jobs running at 10:34 UTC (14 min elapsed). Six executing, six building. No reliable ETA. Do not duplicate. Inspect all selections and evidence after completion.
- Queued 2, 4 · Inventory cs_list.cpp against acceptance, add tests and reconcile all outcomes.
- Blocked · Installed candidate and human acceptance remain separate. No product edits or release activity.
- Completed · Verified branch HEAD 5b780c3 and read governing documents. Resume with gh run list --branch windows/rc9-integration and inspect artifact audit job and shard status.
- 10:39 UTC · 50277436256 queued for regression inspection. All 12 jobs of 50274891897 reached execution. Static plan has 312 unique IDs (11 Android-only), 5,423–5,480 estimated seconds per shard, not an observed completion ETA. The inherited launcher can mask nonzero exits, skips and unanswered dialogs. Queue changed full campaign behind original using workflow concurrency, preserve both. Resume by inspecting handover-evidence and reconcile job logs for SHARD, CASE and U-06 records. No case is accepted from a green job alone.
- Step 2 active · Expanded S-Z04, S-F06/08, W-U01 and U-16/17. Portable controls cover CRLF, missing/duplicate selections, compound failures and missing results. Readiness reports 2,134 references, none missing. Native evidence pending.
- 10:41 UTC · d67d80c campaign 50278102023 pending behind 50274891897. No duplicate original run. See WINDOWS_RC9_COVERAGE.md for feature mapping and remaining manual checks. Inspect offline-results independently of the 312-entry manifest. No installer hash or human acceptance established.
- 10:43 UTC · 50277436256 confirmed 138 suite rows, 23 required failures plus v0810 exploratory. Individual logs are nested in test-output.zip. Reconcile nested checks with tests-run.log before classification.
- 10:50 UTC · Nested audit 50278726039 matched all 125 FAIL lines in test-output.zip to tests-run.log. 23 required failures plus one exploratory suite. Classifying in WINDOWS_RC9_TEST_FINDINGS.md. W-G01 on shard 8 failed the Gpg4win presence check. Run a focused independent recovery probe after hash and signature verification. Preserve both the original and the follow-up.
- Queue native focused m8, v0108a, v0700, v0950f/g, v0100h, ls3, sticky and storyarc. RC9 test changes cover the extra active selection, two UI languages and fallback, 15 built-ins, API 1.6 and removed Android-only file entries. Retain the full source writer scan, author language checks and unresolved release checks.
