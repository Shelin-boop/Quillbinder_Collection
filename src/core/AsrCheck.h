#pragma once
// 0.100.0 (item 140): the test transcription of a speech model, for the add-on "Transcription Model": a whisper.cpp model file
// the writer picked is loaded by the program's AI engine and made to transcribe a short recording. A model file that is damaged
// or not made for the engine can bring the engine down, so the add-on never does this in the program's own process: it starts
// the program again with
//
//     <program> --check-asr-model <model file> <WAV file>
//
// (no window; QCoreApplication only), which prints one line, "OK <the text>" or "ERROR <the reason>", and ends with 0 or 1; a
// crash ends it with another code and no line, which the add-on takes as "the file is refused". The model is loaded on the
// processor (the same on every computer; no graphics driver is asked) and freed again.
#include <QString>

namespace qb {
namespace ai {

struct AsrCheckResult {
    bool ok = false;
    QString text;          // what the model wrote
    QString error;
    double audioSeconds = 0;
    double seconds = 0;    // the transcription (the loading not counted)
};

// in this process (the command below, and the tests)
AsrCheckResult checkAsrModel(const QString &modelFile, const QString &wavFile);
// the command's whole work: prints the line and returns the exit code
int runCheckAsrModelCommand(const QString &modelFile, const QString &wavFile);

// A WAV file (PCM 8/16/24/32 bit or float) as 16 kHz mono; false with the reason
bool readWav16k(const QString &file, QVector<float> *out, QString *error);

} // namespace ai
} // namespace qb
