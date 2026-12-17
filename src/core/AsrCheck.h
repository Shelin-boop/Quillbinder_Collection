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

// Android (1.0): an app cannot start its own program again, so the check runs in a service of the program in a process of
// its own (ModelCheckService, android:process=":modelcheck" in AndroidManifest.xml). Qt starts the program's main() there with
// the argument below; the add-on writes the request into the folder below first, and the service process writes "pid" (its
// process id) and then "result.json" ({"line": "OK <text>" or "ERROR <reason>"}) there, and ends.
constexpr const char *kAsrCheckServiceArgument = "--check-asr-model-service";
// the folder of the request and the result: "asr-check" in the app's own data folder (the same for both processes)
QString asrCheckFolder();
// writes request.json for the service; false with the reason
bool writeAsrCheckRequest(const QString &modelFile, const QString &wavFile, QString *error);
// the service's work in the folder dir: "pid" written, the request read (and removed), the check run, "result.json" written;
// the result's line, and in *code 0 (passed) or 1
QString asrCheckServiceWork(const QString &dir, int *code);
// main() of the service process: low priority, asrCheckServiceWork in asrCheckFolder(), and the process ended (_Exit)
int runAsrCheckService();

} // namespace ai
} // namespace qb
