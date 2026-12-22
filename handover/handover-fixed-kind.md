kind: fixed
areas: other
files: tools/release-handover.py, handover/README.md
suites: handover
state: finished

The release notes list fixed defects under their own heading, Fixed, instead of under Known defects: an entry of a fix has the new kind fixed. An entry of the kind defect, which is for a defect the version still has, is refused unless its state is unfinished.
