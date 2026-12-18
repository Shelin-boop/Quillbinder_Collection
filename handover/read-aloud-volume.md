kind: added
areas: ui, behavior
files: src/core/ReadAloud.*, src/core/ReadAloudAudio.*, src/ui/ReadAloudController.*, tests/fakeqbai/
suites: v0109a, v0100c, v0990n
state: finished

The Read Aloud toolbar has a volume button that drops down a slider from 0 to 200 %, 100 % at first and kept between starts. A change is heard at once: what is queued and not yet played is queued again at the new volume; above 100 % a limiter holds the peaks at -1 dBFS.
