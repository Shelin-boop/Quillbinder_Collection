kind: defect
areas: behavior
files: plugins/media/MediaEngine.cpp
suites: m11
state: finished

A video on a tablet shows its picture again: the tablet's own decoders hand each picture in memory, which the player's view can draw (H.264 and VP9 stayed black). A decoding choice the tablet does not have, such as GStreamer from a computer's settings or profile, gives way to FFmpeg instead of an error.
