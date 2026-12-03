#pragma once
// 0.100.0 (item 145): the nine spelling dictionaries (Spanish, French, Indonesian, Italian, Dutch, Polish, Portuguese
// (Brazil), Russian, Turkish) are no longer add-ons that come with the full version: each is a package of the project's
// release (dictionary-<xx>.qbpkg), downloaded after the writer said yes when that language is chosen (the spelling
// language in File > Options > Editing, or the program's language) and removable in the Add-on Manager. The download is
// the one of the engine packages (ui/AiDownloads); the package must be signed by the project, as every add-on.
//
// This part has no network and no window: the table of the dictionaries, where each one is installed, the address.

#include <QList>
#include <QString>

namespace qb {
namespace dictionaries {

struct Entry {
    QString id;        // the add-on's id: "dictionary-fr"
    QString spell;     // the language of the files: "fr_FR" (AppSettings::spellLanguage)
    QString ui;        // the program's language that wants it: "fr" (language::available())
    QString name;      // English name of the language, for the question: "French"
    qint64 bytes = 0;  // about this size is downloaded
};

const QList<Entry> &all();
// by the spelling language ("fr_FR") or the program's language ("fr"); nullptr when there is none (English, German: those
// dictionaries come with the program or the system)
const Entry *forSpell(const QString &spell);
const Entry *forUi(const QString &code);
const Entry *forId(const QString &id);
// true when the add-on is installed (its files are there; switched off or not)
bool installed(const QString &id);
// 0.100.0 (audit BUILTIN-7): the files are there, but the dictionary is switched off in the Add-on Manager
bool switchedOff(const QString &id);
// the language's name in the program's language
QString languageName(const Entry &e);
// "Download the French dictionary (0.3 MB)?"
QString question(const Entry &e);
// "0.3 MB", "14 MB"
QString sizeText(qint64 bytes);

} // namespace dictionaries
} // namespace qb
