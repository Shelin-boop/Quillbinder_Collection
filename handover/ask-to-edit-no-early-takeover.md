kind: defect
areas: ui, behavior
files: src/core/collab/ClientSession.cpp
suites: ls4
state: finished

Right after a device asked to edit a document another device was writing in, its bar said for a moment that the other device had not answered and offered Take Over, which the host then refused. Until the other device's answer comes, the asking device now counts the whole 20 seconds of waiting, so its bar offers only Cancel and Take Over comes when the waiting time is over.
