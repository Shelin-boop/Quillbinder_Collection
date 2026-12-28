kind: fixed
areas: behavior
files: src/core/Zip.cpp
suites: v0112b
state: finished

A small file that could be opened but not read to its end, and a file that another program was writing on, kept the whole backup from being made. Now a file that cannot be read whole is left out, the backup is named incomplete, the message names the file, and older backups stay; a file that grows meanwhile is saved as it was read. When a drive gets full in the middle of a backup, the message says so.
