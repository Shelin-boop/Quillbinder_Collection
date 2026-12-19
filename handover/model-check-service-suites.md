kind: changed
areas: other
files: plugins/tools/transcription-model/TranscriptionModel.cpp, src/core/AsrCheck.cpp, tests/android/suites/launcher.cpp, packaging/android/android-tests.sh
suites: v0100g, v0990m
state: finished

In test builds the Transcription Model's check passes the suite's engine and data folder to its service process, and the suites' app runs that service as the program does. The suites' tablet gets whisper.cpp's sample recording. Nothing changes in the app itself.
