kind: changed
areas: behavior
files: src/core/ReadAloudAudio.cpp, src/core/ReadAloudAudio.h, src/core/ReadAloud.cpp
suites: v0106c
state: finished

Read Aloud measures each sentence while reading and brings it to -21 LUFS, changing it by 6 dB at most, so voices that read louder or softer from run to run sound even.
