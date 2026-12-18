# Windows RC9 test findings

Baseline regression: [50225280805](https://github.com/Shelin-boop/Quillbinder_Windows/actions/runs/50225280805).

138 suites executed; 23 reported failed; one exploratory suite also reported failures (runner accounting retained as reported). Compilation and 57 program/setup/layout checks passed. The console only exposes a subset of detailed suite results. Missing details remain unclassified, not passed.

## Verified console findings

- v050 rc=2 pass=12 fail=2 time=2s 2 failure(s)
- v050 FAIL  the Windows release workflow builds, checks, needs a clean Windows system test and publishes from main
- v050 FAIL  README names the Windows download (rc9) and where the sources are; THIRD-PARTY.md names Windows' parts
- v0810 rc=2 pass=40 fail=2 time=45s 2 failure(s) (explore)
- v0810 FAIL  S-02, S-11: the release is published only after the full test suite and the code check have passed
- v0810 FAIL  S-11: the code check (cppcheck) is a job of the release

## Triage

- v050 and v0810: release workflow/documentation acceptance gaps; not evidence of runtime defects. Do not publish or sign during this campaign.
- Remaining failed suites: classification pending full artifact inspection.
- System/usability workflow restored; execution and coverage not yet verified.
- Human usability acceptance remains separate.
- Product fixes deferred to next approved Windows baseline.
