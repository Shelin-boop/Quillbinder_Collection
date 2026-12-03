# Add-on "Transcription Model" (0.100.0, item 140): a writing tool that lets the writer pick a whisper.cpp model file for Speech
# Transcription. Qt Core, Gui and Widgets only (no library of its own; the test transcription runs in a process of the program).
qb_tool_plugin(qb-transcription-model TranscriptionModel.cpp TranscriptionModel.h)
