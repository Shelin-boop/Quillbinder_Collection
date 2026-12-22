kind: added
areas: other
files: tools/security-watch.py, tools/security-watch.json
suites: secwatch
state: finished

The Android line's security watch now also asks OSV (GitHub's advisory database) about the GitHub actions its workflows use, each at the version of the commit it is pinned to; Dependabot, which does this for Linux, reads its settings from the Linux line's main only. The check fails when the list and the workflows' actions differ, so an updated action needs the list updated too.
