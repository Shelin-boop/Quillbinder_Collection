# handover/

One file per change of the program, `<short-name>.md`, added in the same commit as the change. tools/release-handover.py
reads the files added or changed since the previous release into RELEASE_HANDOVER.md; a release then removes them here.

The format: five lines, a blank line, then one to three sentences in plain words (no abbreviations with periods).

    kind: added | changed | fixed | removed | defect
    areas: one or more of ui, behavior, file-format, interface, protocol, other
    files: the program files it covers, separated by commas (a pattern with * is allowed, a folder ends with /)
    suites: the suite IDs of tools/run-all-tests.sh that test it, separated by commas (empty when none does)
    state: finished | unfinished

    What changed, as the program shows or does it.

Check them with `python3 -I tools/release-handover.py --check-entries`.

A defect that the change fixes has the kind fixed (listed under 1 Functionality, Fixed). The kind defect is for a defect the
version still has, with the state unfinished, and is listed under "Known defects". The entries of this line up to Android
0.110.0 wrote a fixed defect as kind defect with the state finished; the tool reads those as fixed.
