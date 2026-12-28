kind: fixed
areas: behavior
files: src/core/collab/Service.cpp
suites: v0112n, ls5
state: finished

Live Sync also calls a device at the address where it was heard of last, and at each address once. The server for encrypted projects needed that to find a device again whose address had changed while the locks were closed; in the app no effect is known.
