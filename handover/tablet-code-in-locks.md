kind: fixed
areas: behavior
files: src/core/SyncSafety.cpp, src/core/SyncSafety.h, src/core/WorkMarks.cpp, src/core/SaveBatch.cpp, src/core/Project.cpp, src/ui/ProjectCryptoUi.cpp
suites: v0114t, v064, v0810
state: finished

Every tablet has a code of its own in the lock files of a project, so a project that is open on another tablet in a synced folder is reported as open there. Up to 0.113.0 all tablets had the same code. A lock that an earlier version left behind on the same tablet does not keep it out.
