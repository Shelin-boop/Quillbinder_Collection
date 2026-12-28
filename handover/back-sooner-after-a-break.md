kind: fixed
areas: behavior
files: src/core/collab/Service.cpp
suites: ls10
state: finished

After a break in Live Sync a device is called first at the address that worked last. Before, it could be another of its addresses that leads nowhere, and the connection came back only after ten seconds or more; no text was lost.
