#pragma once
// 0.102.0 (item 199): the program's side of the package "voice-engine" (libqbvoice, engines/qbvoice, src/tools/QbVoice.h): Read
// Aloud's small voices, Pocket TTS and Phonon, on the processor alone. As the AI engine (core/AiEngine.h): an add-on package that
// comes with the first small voice the writer downloads on Read Aloud's page, never by default; the program has no link-time
// dependency on it and opens it with QLibrary when a small voice reads for the first time. The model (ai::Model with the kinds
// QBAI_TTS_POCKET and QBAI_TTS_PHONON) calls through the table; the sound output and Sonic (speed, pitch) come from the AI engine, as
// for Qwen3-TTS.
#include "tools/QbVoice.h"

#include <QMutex>
#include <QString>

class QLibrary;

namespace qb {
namespace ai {

QString voiceEngineId();   // "voice-engine"

// The library of the installed package that this processor can run ("" when the package is not installed, switched off or built for
// other libraries). The test switch QB_VOICE_ENGINE_LIB names a library to take instead.
QString voiceLibrary();
// "the package is installed and usable" (cheap: no library is loaded)
bool voiceEngineUsable(QString *why = nullptr);

class VoiceEngine
{
public:
    static VoiceEngine &instance();
    // Loads libqbvoice once (from any thread); false with the reason.
    bool ensureLoaded(QString *error = nullptr);
    const qbvoice_api *api() const { return m_api; }
    bool isLoaded() const { return m_api != nullptr; }
    QString version() const;
    // Tests: forget the loaded library (only when no model is loaded).
    void unloadForTests();

private:
    VoiceEngine() = default;
    QMutex m_mutex;
    QLibrary *m_lib = nullptr;
    const qbvoice_api *m_api = nullptr;
};

} // namespace ai
} // namespace qb
