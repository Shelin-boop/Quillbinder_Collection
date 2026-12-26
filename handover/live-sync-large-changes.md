kind: fixed
areas: behavior, protocol
files: src/core/collab/ChangeUnits.cpp, src/core/collab/ServiceClient.cpp, src/core/collab/TakeIn.cpp, src/core/collab/HostSession.cpp, src/core/collab/ClientSession.cpp, src/core/collab/IndexDiff.cpp, src/core/collab/Outbox.cpp, src/core/collab/Service.cpp
suites: v1101l, lsr
state: finished

Live Sync: a save with hundreds of documents, such as an import or an emptied Trash, goes in parts and arrives; before, it could be refused as a whole or was never sent. A folder with documents that is deleted for good is no longer refused, and of a refused change only the refused part waits for the writer's answer. When much is saved at once, a device no longer copies the whole project again after every second part, and what is deleted meanwhile does not come back.
