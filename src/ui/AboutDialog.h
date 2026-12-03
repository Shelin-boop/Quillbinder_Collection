#pragma once
// Help > About (0.100.0, item 143): two tabs, "About" (the version, credits, license and the parts of other projects) and
// "AI models" (the licenses and details of every AI model of the catalog, Translation Helper's licenses, and the long
// explanations that the settings pages of the AI functions leave out). A settings page that lost text has a small "Details..."
// link (detailsLink) that opens this window at the tab "AI models", at the part of its function.
#include <QString>

class QPushButton;
class QWidget;

namespace qb {
namespace aboutdialog {

// the parts (anchors) of the tab "AI models"
inline QString partGeneral() { return QStringLiteral("general"); }           // the cores, the memory rules, the catalog
inline QString partReadAloud() { return QStringLiteral("readaloud"); }
inline QString partSpeech() { return QStringLiteral("speech"); }
inline QString partHandwriting() { return QStringLiteral("handwriting"); }
inline QString partTranslation() { return QStringLiteral("translation"); }

// the HTML of the tab "AI models": one part per function, each model of the catalog with its license (from the catalog),
// Translation Helper's licenses (from the add-on, when it is installed)
QString aiModelsHtml();

// opens the window (modal); tab "ai" shows the tab "AI models" at the part `part` (empty: the top), anything else the tab "About"
void show(QWidget *parent, const QString &tab = QString(), const QString &part = QString());

// a small flat "Details..." button (object name "detailsLink", property "aboutPart") that opens Help > About at that part of the
// tab "AI models"
QPushButton *detailsLink(const QString &part, QWidget *parent);

// the AI note of a page (object name "aiNote": "Made by an AI model on this computer.") with the "Details..." link after it, in one row
// (object name "aiNoteRow"); the one line that a page of an AI function keeps from its explanation
QWidget *aiNoteRow(const QString &part, QWidget *parent);
QString aiNoteText();

// the objects of the window (the tests find them by these names)
inline const char *boxName() { return "aboutBox"; }
inline const char *tabsName() { return "aboutTabs"; }
inline const char *aiTextName() { return "aboutAiModels"; }

// the plain text of a label shortened to one line: the first sentence when the whole is longer than `max` characters, cut at a
// word with "..." when that is still longer
QString oneLine(const QString &text, int max = 100);

} // namespace aboutdialog
} // namespace qb
