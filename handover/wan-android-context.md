kind: defect
areas: behavior
files: src/core/WanEngine.cpp, src/core/WanEngine.h, engines/qbwan/lib/src/lib.rs, engines/qbwan/lib/Cargo.toml, engines/qbwan/Cargo.lock, tools/security-watch.json
suites: wan1
state: finished

Live Sync over the internet gives the WAN library the app's Java VM and Context when it loads it on a tablet. Without them a thread of the library ended with an error at the first connection and the tablet's DNS servers were not read, so a sync server named by its host name could not be reached.
