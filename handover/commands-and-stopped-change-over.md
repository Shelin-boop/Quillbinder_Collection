kind: fixed
areas: ui, behavior
files: src/core/crypto/ProjectKeys.cpp, src/core/OldVersion.cpp, src/ui/ChangeOver.cpp
suites: v0113c, v0113d, v0113k
state: finished

The commands of Help > Encryption of Projects that decrypt a project with GnuPG alone work also when the project's folder is typed with a slash at its end. When Change Over... is stopped and its copy of the old version cannot be deleted at once, for example because a virus scanner reads it, the program tries again for five seconds and otherwise names the folder that stayed.
