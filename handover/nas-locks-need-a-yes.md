kind: changed
areas: ui, behavior, protocol
files: src/core/collab/ServerLocks.*, src/core/collab/ServiceVault.cpp, src/core/collab/Service.h, src/ui/LiveSync*
suites: v0112n
state: finished

Changing the locks of the encrypted projects on the server's page takes effect only after a yes on one of the devices that the locks allow so far; the question names the new locks and every new device. When none of these devices is left, the page sets the encrypted projects and their locks aside, whole and still encrypted, and new locks can be set up.
