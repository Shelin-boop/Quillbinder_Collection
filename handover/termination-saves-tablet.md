kind: defect
areas: behavior
files: src/core/CrashGuardAndroid.cpp
suites: 
state: finished

On the tablet a SIGTERM, SIGINT or SIGHUP now saves the project and ends the app normally, as on a computer; before, the app ended at once and lost what was typed since the last automatic save. If the save cannot run within 30 s (a process Android holds still), the app ends all the same. Android itself still ends an app it has put away without a signal of this kind, after saving it then.
