kind: fixed
areas: behavior
files: src/ui/ChangeOver.cpp
suites: v0113s, v0113c
state: finished

Change Over left out every other device without saying so when the copy of the old version and the backup before it took longer than twelve seconds, which is every large project. Each device then had to ask for access, and a server was not asked to keep the old version. Which devices get the new key is settled now at the moment the button is pressed.
