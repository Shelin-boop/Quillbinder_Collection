#pragma once
// 0.100.0 (item 138): the presets of Read Aloud. A preset is a named set of the voice, the two style steps (emotion and expression),
// the sliders (speed, pitch, the pauses, the liveliness, the fixed seed) and a tick that decides whether the toolbar's drop-down
// shows it. It belongs to its voice's language.
//
//  - Built-in presets: every voice in every language the model speaks, with the three styles of 0.99.0 (calm, neutral, action), as
//    they were the voices and styles of the toolbar's menu: "Female 1 · Neutral". They cannot be changed or deleted; the writer can
//    copy them, switch their tick and hide them (a hidden preset is neither in the toolbar nor in the page's list until it is shown
//    again). The neutral ones have the tick from the start.
//  - Own presets: added, changed, copied and removed on File > Options > Read Aloud.
//  - Kept per computer in the program's settings (group readaloud/presets, JSON), never in a project.
//
// Presets carry plain values; Settings keeps the values in use (Settings::presetId only names where they came from), so that the
// reading code needs nothing of this file. choose() puts a preset's values into Settings.
#include "core/ReadAloud.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace readaloud {
namespace presets {

struct Preset {
    QString id;                     // "builtin:<lang>:<voice>:<style>" or "own:<number>"
    QString name;
    QString language;               // the voice's language ("en", "de", ...)
    QString voice = QStringLiteral("female1");
    int emotion = 3;                // 1 (whiny) .. 5 (happy)
    int expression = 3;             // 1 (calm) .. 5 (active)
    double speed = 1.0;             // 0.7 .. 1.4
    double pitch = 1.0;             // 0.5 .. 2.0
    double temperature = 0;         // 0: the engine's default
    qint64 seed = -1;               // -1: random
    int sentencePauseMs = 250;
    int paragraphPauseMs = 700;
    double innerPauseFactor = 1.0;
    bool toolbar = true;            // the tick: shown in the toolbar's drop-down
    bool builtIn = false;
    bool hidden = false;            // built-ins only
    bool isValid() const { return !id.isEmpty(); }
};

QString builtInId(const QString &language, const QString &voice, const QString &style);   // "builtin:de:female1:neutral"
// the built-in presets of a language with the writer's ticks and hidden marks
QList<Preset> builtIns(const QString &language);
// the built-in ones and the writer's own of a language (the page's list: hidden ones only with `withHidden`)
QList<Preset> all(const QString &language, bool withHidden = false);
// what the toolbar's drop-down shows: the ticked, not hidden presets of a language
QList<Preset> toolbarList(const QString &language);
Preset byId(const QString &id);               // an invalid preset when there is none

// A new own preset (name made unique by adding a number), returns its id. The values are clamped.
QString add(const Preset &p);
// Changes an own preset (the id decides); false for a built-in or an unknown id
bool change(const Preset &p);
// Removes an own preset; false for a built-in or an unknown id
bool remove(const QString &id);
// A copy (own) of any preset: name "<name> copy"; returns the new id ("" when the id is unknown)
QString copy(const QString &id);
// The tick of a preset (built-in or own)
bool setToolbar(const QString &id, bool on);
// Hides or shows a built-in preset; false for an own preset
bool setHidden(const QString &id, bool hidden);

// The values of a preset in Settings (voice, emotion, expression, sliders, presetId; not the language, model or device). The language
// of Settings stays as it is unless `withLanguage`.
void apply(Settings &s, const Preset &p, bool withLanguage = false);
// A preset made from the values in Settings (id and name empty)
Preset fromSettings(const Settings &s);
// The preset of the same voice and style in another language when `id` is a built-in one; else the first ticked preset of that
// language with the voice; else the neutral built-in one of the voice
QString counterpart(const QString &id, const QString &language);
// for the checks: forget everything the writer changed
void resetAll();

} // namespace presets
} // namespace readaloud
} // namespace qb
