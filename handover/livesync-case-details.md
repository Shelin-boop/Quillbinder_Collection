kind: changed
areas: other
files: tests/crashsafe/driver.cpp, tests/crashsafe/cs_livesync.cpp
suites: 
state: finished

The system test's Live Sync cases now say more when they fail. S-F08 names the Recovery Drafts command's state, the open windows and what the second device's Live Sync counts (role, state, requests not yet confirmed, recovery drafts) and where that device's unsaved text went (in chapter one on the host or on that device), and asks for the command for up to 20 s until it is offered, then chooses it once; the test driver keeps a short log of what each window's Live Sync client was told (the host's answers, drafts kept, locks, edit requests) and of its own typing (start, end, the editor turning read-only), which S-F08 records with whether the second device was still typing at the takeover; S-F09 notes when the second device's keys were handled, counted from the first device's last key. Nothing changes in the app.
