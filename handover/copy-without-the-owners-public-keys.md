kind: fixed
areas: behavior, protocol
files: src/core/collab/KeyAccess.*, src/core/collab/Service.cpp
suites: v0115n, v0112n
state: finished

A device that joined an encrypted project of before 0.113 on a server before it was allowed there gets the public parts of the owner's keys when it is allowed, and goes on in the copy that it has. Before, the server ended this copy, and the device had to join once more.
