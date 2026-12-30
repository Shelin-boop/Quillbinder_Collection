#pragma once
// The recovery sheet of an encrypted project (0.113.0, core/crypto/ProjectKeys.h): the six words that the program chooses are shown once,
// written down, and two of them are typed back before anything is encrypted. They are kept nowhere. And the box that asks for
// the words of a sheet: to open a project or a backup on a device that has no access to it, and to try a sheet out.
// (Android) On Linux and Windows the sheet can be printed as well. The print window of a tablet knows no printer: it can only write a PDF file, and the
// six words would lie readable in a folder of the tablet, or in whatever takes that folder to another place. So the words are written by hand here.
#include <QString>

#include <functional>

class QWidget;

namespace qb {
namespace sheetui {

struct Sheet {
    QString title;    // of the project
    QString id;       // "K7T2M", as the project's backups carry it
    QString number;   // "3F7A-21C0": which sheet it is
    QString words;    // six, with single spaces
    QString device;   // where it was made
    QString date;     // yyyy-mm-dd
    QString replaces; // the number of the sheet that it takes the place of ("": the project's first)
};

// Shows the sheet, then asks for two of its words. True when both were right: only then the keys may be used.
bool confirm(QWidget *parent, const Sheet &sheet);

// Asks for the six words of a sheet until `attempt` is content with them: it returns "" when they were right, else a sentence for the writer. False
// when the writer turned away. `go`: the text of the button.
bool askWords(QWidget *parent, const QString &title, const QString &text, const QString &number, const QString &go,
              const std::function<QString(const QString &words)> &attempt);

// What to say while the words are being typed: "" or a sentence that names those that are in no sheet of Quillbinder's
QString unknownWords(const QString &typed);

// what the suites put in place of the two windows
struct Hooks {
    std::function<bool(const Sheet &)> confirm;
    std::function<QString(const QString &number)> words; // "" canceled
};
Hooks &hooks();

} // namespace sheetui
} // namespace qb
