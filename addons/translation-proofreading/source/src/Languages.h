#pragma once
// 1.5: the languages the Translation Helper translates between (0.108.0 of the program: English and German only).
// Qt Core only (the checks compile it alone).
//
// 2.0: one chat model (Qwen3) translates between them; this file knows the languages and detects them.
#include <QList>
#include <QString>
#include <QStringList>

namespace tp {

struct Language {
    QString code;      // "en", "de"
    QString english;   // the name in English ("German")
    QString native;    // the name in the language itself ("Deutsch")
};

// English and German.
const QList<Language> &languages();
bool isLanguage(const QString &code);
QString languageName(const QString &code);        // "German"
QString nativeName(const QString &code);          // "Deutsch"
// "Deutsch (German)", for a drop-down list; English: "English"
QString languageLabel(const QString &code);

// 2.0: the language a text is written in, English or German (by letters and by the most frequent words of each language); the
// score is how sure it is (0: nothing to go by, the text has no letters of a known language; the result is then "en"). A single
// word has few clues: "known" stays false when only letters (not words) decided.
QString detectLanguageOf(const QString &text, int *score = nullptr);
// The codes as the settings keep them, "auto" not included.
QStringList languageCodes();

// The id of the dictionary of a language: "wiktionary-<code>" (English has none: WordNet is built in).
QString dictionaryIdFor(const QString &code);

// The language the program speaks now: the environment variable QB_LANGUAGE, else the setting "app/language" of the
// program (read from its own settings, the tool interface does not tell it), else the system's language; one of the
// two, "en" when it is neither. `system` is the name of a locale ("de_DE") for the last case.
QString languageFromSettings(const QString &envValue, const QString &settingValue, const QString &systemLocaleName);

} // namespace tp
