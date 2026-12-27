kind: fixed
areas: behavior
files: src/core/collab/HostBackup.cpp
suites: lsr, ls8
state: finished

Live Sync: the program could crash when another device took over the hosting while this one waited for a snapshot. A snapshot in that moment is refused with a sentence that says why. A host that was killed during a snapshot no longer counts the document's text as changed at its next start.
