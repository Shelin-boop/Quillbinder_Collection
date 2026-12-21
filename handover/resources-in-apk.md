kind: defect
areas: other
files: CMakeLists.txt
suites: v050, v0930e, v0650, v0104a
state: finished

The build file had lost the line that names the program's resources when the Linux parts left it, so the app and the suites' app were built without icons, manual, quick start, welcome project, legal texts and license list (the APK of run 50493954094 started, but its buttons had no icons). The line is back, and configure stops when the resource list is missing.
