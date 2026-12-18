kind: defect
areas: behavior, ui
files: src/main.cpp, src/ui/FullInstallWindow.cpp, src/ui/LiveSyncServiceControl.cpp, src/ui/MainWindowLiveSync.cpp, src/ui/ProjectCryptoUi.cpp
suites: audit1
state: finished

The program as released no longer obeys the test switch QB_NO_DIALOGS, which had come back into five places since the audit of
0.80.0 made it a test switch: a failed encryption or decryption of a project, an incomplete installation of the program's parts
and Live Sync's warning at the end are always shown again. A check of the sources finds any test switch read by the released program.
