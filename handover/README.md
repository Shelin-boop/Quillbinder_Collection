# handover/

One file per change of the program, `<short-name>.md`, added in the same commit as the change. tools/release-handover.py
reads the files added or changed since the previous release into RELEASE_HANDOVER.md; a release then removes them here.

The format: five lines, a blank line, then one to three sentences in plain words (no abbreviations with periods).

    kind: added | changed | removed | defect
    areas: one or more of ui, behavior, file-format, interface, protocol, other
    files: the program files it covers, separated by commas (a pattern with * is allowed, a folder ends with /)
    suites: the suite IDs of tools/run-all-tests.sh that test it, separated by commas (empty when none does)
    state: finished | unfinished

    What changed, as the program shows or does it.

A defect that this change fixes has the kind changed; the kind defect is for a defect that the version still has, which the
handover lists under "Known defects" (0.109.0 rc10's handover listed twelve fixes there and was corrected by hand).

Check them with `python3 -I tools/release-handover.py --check-entries`.
