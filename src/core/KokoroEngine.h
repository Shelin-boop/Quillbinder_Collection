#pragma once
// 0.100.0 (item 141): the program's side of the Kokoro engine package ("kokoro-engine": libqbkokoro with espeak-ng, its own ONNX
// Runtime, src/tools/QbKokoro.h). As the AI engine (core/AiEngine.h): an add-on package installed from Read Aloud's page, never by
// default; the program has no link-time dependency on any of it and opens libqbkokoro with QLibrary when Kokoro reads for the first
// time. The model (ai::Model with the kind QBAI_TTS_KOKORO) calls through the table; the sound output and Sonic (pitch) still come
// from the AI engine, as for Qwen3-TTS.
#include "tools/QbKokoro.h"

#include <QMutex>
#include <QString>

class QLibrary;

namespace qb {
namespace ai {

QString kokoroEngineId();   // "kokoro-engine"

// The files of the installed package ("" when it is not installed, switched off or built for other libraries). The test switches
// QB_KOKORO_ENGINE_LIB, QB_KOKORO_ESPEAK_DATA and QB_KOKORO_ORT_LIB name a library, espeak-ng's data folder and ONNX Runtime to take
// instead (the suites use the build folder's own libqbkokoro and the system's data).
QString kokoroLibrary();
QString kokoroEspeakData();
// the package's own ONNX Runtime, else the one of the Handwriting engine package
QString kokoroOnnxRuntime();
// "the package is installed and usable" (cheap: no library is loaded)
bool kokoroEngineUsable(QString *why = nullptr);

class KokoroEngine
{
public:
    static KokoroEngine &instance();
    // Loads libqbkokoro once (from any thread); false with the reason.
    bool ensureLoaded(QString *error = nullptr);
    const qbkokoro_api *api() const { return m_api; }
    bool isLoaded() const { return m_api != nullptr; }
    QString version() const;
    // Tests: forget the loaded library (only when no model is loaded).
    void unloadForTests();

private:
    KokoroEngine() = default;
    QMutex m_mutex;
    QLibrary *m_lib = nullptr;
    const qbkokoro_api *m_api = nullptr;
};

// The text as the model's phoneme string (the phonemizer alone, for the checks and the pronunciation list's test): false with the reason.
bool kokoroPhonemize(const QString &language, const QString &text, QString *phonemes, QString *error);

} // namespace ai
} // namespace qb
