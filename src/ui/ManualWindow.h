#pragma once
// The user manual's window (0.94.0). Before, F1 opened one text of about 36 screens without a contents list, a search or
// jumps. Now the window has
//   - a contents list of the manual's headings on the left (a click jumps to the heading),
//   - a search field above the text (Ctrl+F; Return and Shift+Return, or the buttons, go to the next and the previous hit;
//     a line says which hit of how many is shown; all hits are marked in the text),
//   - and F1 opens the section that belongs to what is on the screen: the main views, the inspector's tabs and the main
//     dialogs have a section (manualhelp::sectionFor...); a dialog without one opens the start of the manual.
#include <QDialog>
#include <QList>
#include <QPointer>
#include <QTextCursor>
#include <functional>

class QAction;
class QLabel;
class QLineEdit;
class QTextBrowser;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QUrl;

namespace qb {

// Words in angle brackets that stand for something ("<computer>") are written as text, so that Qt's Markdown reader does
// not take them for HTML tags and cut the text off (the manual, the developer guide and the quick start use it)
QString escapePlaceholders(const QString &md);

// 0.99.0: fills {{LABEL}} in a document with the program's label ("beta"). A release without a label (1.0.0 and later):
// "-{{LABEL}}" in a file name goes, and a line that only talks about the label ("... is {{LABEL}} software") is left out
QString applyLabel(QString text);

class ManualWindow : public QDialog
{
    Q_OBJECT
public:
    // text: the Markdown of the manual with its placeholders filled in
    ManualWindow(const QString &markdown, const QString &title, const QString &objectName, QSize size, QWidget *parent = nullptr);

    // Scrolls to the first heading whose text (without its number) is `section` (exactly, else starting with it, else
    // containing it; any case); false when there is none (the start is shown then)
    // 0.95.0 (item 102): a translated manual has the headings of docs/manual.md in the same number, level and order; the
    // section names the program asks for are English, so with the English Markdown given here a section is found by its
    // place in the English list of headings and shown in this text
    bool showSection(const QString &section);
    void setEnglishSource(const QString &englishMarkdown) { m_english = englishMarkdown; }
    // the headings of a Markdown text as the window lists them (level 1 to 3), for the checks too
    static QStringList headingsOf(const QString &markdown);
    // the headings in the contents list, as text (for the checks)
    QStringList headings() const;
    // the search (for the checks): puts the text into the field and marks the hits; returns their number
    int search(const QString &text);
    int hitCount() const { return int(m_hits.size()); }
    int currentHit() const { return m_current; }   // 0-based, -1 when there is none
    void nextHit(bool forward = true);
    // the text of the heading the window shows at its top (for the checks)
    QString topHeading() const;
    // 0.112.0, for the guides with links of their own (ui/NasGuide.h): a click on a link goes to the handler first; when it says false, the
    // link opens in the browser as always. Links with a scheme of the program's own ("qb-...") look like buttons.
    void setLinkHandler(std::function<bool(const QUrl &)> handler);
    // a line below the text for a while: what a click has just done
    void showNote(const QString &text);
    // the words in the empty search field (standard: those for the manual)
    void setSearchHint(const QString &text);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void buildContents();
    void jumpTo(int position);
    void markHits();
    void showHit(int index);

    QTextBrowser *m_text = nullptr;
    QTreeWidget *m_contents = nullptr;
    QLineEdit *m_find = nullptr;
    QLabel *m_count = nullptr;
    QLabel *m_note = nullptr;
    QToolButton *m_prev = nullptr, *m_next = nullptr;
    struct Heading {
        QString text;
        int level = 0;
        int position = 0;
    };
    QList<Heading> m_headings;
    QString m_english; // the English manual when this one is a translation
    QList<QTextCursor> m_hits;
    int m_current = -1;
};

namespace manualhelp {

// The section of the manual for a dialog or another window of the program (its class decides); empty: none, the start
QString sectionForWindow(const QWidget *window);
// The section for the inspector's tab (Inspector::Tab number; extraKey: the key of a tool tab of the add-ons)
QString sectionForInspectorTab(int tab, const QString &extraKey);
// F1 in a dialog or a window other than the main window (the main window's action does it there): opens the manual at
// the section of that window. `manual` is the action "User Manual" (its shortcut is the key). Installed once.
void installF1(QAction *manual, QWidget *mainWindow);

} // namespace manualhelp

// Opens (or shows again) the manual's window; section: a heading to show (see ManualWindow::showSection), empty: the
// start. parent: the main window or the dialog the question came from (a modal dialog blocks a window that is not its
// child).
void showManualAt(QWidget *parent, const QString &section);
// The window now open (for the checks), null when none
ManualWindow *manualWindow();

} // namespace qb
