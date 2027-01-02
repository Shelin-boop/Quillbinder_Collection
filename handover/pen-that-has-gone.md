kind: fixed
areas: ui, behavior
files: packaging/android/package/src/io/github/shelin_boop/quillbinder/PenActivity.java, src/android/MobilePen.cpp, src/ui/PenInput.h, src/ui/PenInput.cpp
suites: v0990j, v0116a
state: finished

A pen that went up and did not hover afterwards (one that cannot, or that is taken away at once), and one whose stroke Android took away, counted as near until its next use: a finger scrolled instead of writing in handwriting, and did nothing in the finished pages of the revision pass. Now what Android says about the pen counts, and going up is going away until it hovers. Nothing changes on Linux and Windows, where the system does not tell of the pen itself.
