kind: defect
areas: behavior
files: src/core/Project.*, src/core/DocumentStore.cpp
suites: v0109b, v0940a
state: finished

The daily writing history counts the first change of a day, and a computer that starts the day on a project with today's totals from another computer goes on from them instead of setting them back to zero (the fix of Windows 0.109.0).
