#pragma once
// 0.100.0 (item 145): a spelling dictionary that is not on this computer is offered for download when its language is chosen
// (the spelling language in File > Options > Editing, or the program's language): "Download the French dictionary (0.3 MB)?".
// On Yes the project's package of this version is downloaded (ui/AiDownloads: the address is built from the release tag, the
// package must be signed by the project) and installed; the writer can cancel while it downloads. Nothing is fetched without a Yes.

#include "core/Dictionaries.h"

#include <QString>

class QWidget;

namespace qb {
namespace dictoffer {

// Asks and downloads; true when the dictionary is installed afterwards (it was before, or the download worked). A failure is
// told in a message box. No question when the dictionary is installed already.
bool offer(QWidget *parent, const dictionaries::Entry &e);
// The same for a spelling language such as "fr_FR": true also when there is nothing to offer (English, German ...).
bool offerForSpell(QWidget *parent, const QString &spell);

// After a change of the program's language (REST-11): asks whether the texts are checked in the dictionary's language from now on;
// the answer No is the default, and the language the texts are checked in is not changed by the download alone.
bool offerSwitchSpelling(QWidget *parent, const dictionaries::Entry &e, const QString &currentSpell);

} // namespace dictoffer
} // namespace qb
