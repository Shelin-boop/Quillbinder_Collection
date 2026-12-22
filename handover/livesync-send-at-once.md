kind: changed
areas: behavior
files: src/core/collab/net/ByteStream.cpp
suites: ls1
state: finished

Live Sync's network connections send each message as soon as it is ready, instead of waiting until the other device has confirmed the one before, so that words written in a shared document show sooner on the other devices.
