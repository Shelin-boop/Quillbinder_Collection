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
