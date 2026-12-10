# The package "Small Voices Engine" (0.102.0, item 199)

`libqbvoice` (`engines/qbvoice`, Rust over the crate `ptts`; interface `src/tools/QbVoice.h`), the engine of Read Aloud's small voices
Pocket TTS and Phonon. The program opens it with QLibrary (`core/VoiceEngine.h`) when such a voice reads for the first time; there is no
link-time dependency. It is downloaded with the first small voice (`ui/AiDownloads.cpp`), never by default.

`tools/build-qbvoice.sh linux` builds the two files: `libqbvoice-avx2.so.1` for processors with AVX2 and `libqbvoice.so.1` for older ones.
`stage.sh` leaves the package out with a message while they are missing. `tools/check-engine-package.py` checks a finished package.

It takes the place of the package "Kokoro Engine" (0.100.0 to 0.101.x) on Linux; Windows and Android follow with their own 0.102.0.
