kind: fixed
areas: behavior
files: src/core/collab/ClientSettle.cpp, src/core/collab/Reconcile.cpp, src/core/collab/Reconcile.h
suites: lsr, v0111r
state: finished

Live Sync, two rare cases of a project on several devices: what was typed got no answer when the host's drive was full and an earlier change to the same document was still held up there; and when two devices went on writing in the same document without a pause after they met, the question which version stays came only when one of them paused.
