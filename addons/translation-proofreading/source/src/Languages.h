#pragma once
// 1.5: the eleven languages the Translation Helper translates between, and which models a pair of them needs.
// Qt Core only (the checks compile it alone).
//
// 2.0: one chat model (Qwen3) translates between any two of them; this file knows the languages and detects them.
#include <QList>
#include <QString>
#include <QStringList>

namespace tp {

struct Language {
    QString code;      // "en", "de", "es", "fr", "pt", "it", "ru", "id", "tr", "pl", "nl"
    QString english;   // the name in English ("Spanish")
    QString native;    // the name in the language itself ("Español"); Portuguese is Brazilian
};

// All eleven, English and German first, then in the order of the program's languages.
const QList<Language> &languages();
bool isLanguage(const QString &code);
QString languageName(const QString &code);        // "Spanish"
QString nativeName(const QString &code);          // "Español"
// "Español (Spanish)", for a drop-down list that is read by writers of any language; English: "English"
QString languageLabel(const QString &code);

// 2.0: the language a text is written in, among the eleven (by letters and by the most frequent words of each language); the
// score is how sure it is (0: nothing to go by, the text has no letters of a known language; the result is then "en"). A single
// word has few clues: "known" stays false when only letters (not words) decided.
QString detectLanguageOf(const QString &text, int *score = nullptr);
// The eleven codes as the settings keep them, "auto" not included.
QStringList languageCodes();

// The id of the dictionary of a language: "wiktionary-<code>" (English has none: WordNet is built in).
QString dictionaryIdFor(const QString &code);

// The language the program speaks now: the environment variable QB_LANGUAGE, else the setting "app/language" of the
// program (read from its own settings, the tool interface does not tell it), else the system's language; one of the
// eleven, "en" when it is none of them. `system` is the name of a locale ("de_DE") for the last case.
QString languageFromSettings(const QString &envValue, const QString &settingValue, const QString &systemLocaleName);

} // namespace tp
