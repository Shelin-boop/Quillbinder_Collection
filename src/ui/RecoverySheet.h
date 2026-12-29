#pragma once
// The recovery sheet of an encrypted project (0.113.0, core/crypto/ProjectKeys.h): the six words that the program chooses are shown once,
// printed or written down, and two of them are typed back before anything is encrypted. They are kept nowhere. And the box that asks for
// the words of a sheet: to open a project or a backup on a device that has no access to it, and to try a sheet out.
#include <QString>

#include <functional>

class QPainter;
class QPrinter;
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

// Shows the sheet (Print...), then asks for two of its words. True when both were right: only then the keys may be used.
bool confirm(QWidget *parent, const Sheet &sheet);

// Asks for the six words of a sheet until `attempt` is content with them: it returns "" when they were right, else a sentence for the writer. False
// when the writer turned away. `go`: the text of the button.
bool askWords(QWidget *parent, const QString &title, const QString &text, const QString &number, const QString &go,
              const std::function<QString(const QString &words)> &attempt);

// What to say while the words are being typed: "" or a sentence that names those that are in no sheet of Quillbinder's
QString unknownWords(const QString &typed);

// The two sides of the sheet: the words, and how to open the project and its backups with them. page: 0 or 1. The painter's units are 1/96 inch,
// the page is `width` wide and `height` high in them.
void paintPage(QPainter *painter, double width, double height, const Sheet &sheet, int page);
bool print(QPrinter *printer, const Sheet &sheet);

// what the suites put in place of the two windows
struct Hooks {
    std::function<bool(const Sheet &)> confirm;
    std::function<QString(const QString &number)> words; // "" canceled
    std::function<bool(QPrinter *)> choosePrinter;
};
Hooks &hooks();

} // namespace sheetui
} // namespace qb
