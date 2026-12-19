kind: removed
areas: behavior
files: src/ui/UpdateChecker.cpp, src/ui/UpdateChecker.h
suites: w3
state: finished

The check for updates installs add-ons and opens the new APK's download, nothing else: the paths that put a new AppImage in place of the running one or started a computer's setup program are gone, since those offers never reach a tablet. The update file's other systems' blocks are still read as before.
