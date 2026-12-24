#pragma once
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTextLayout>

class QTextBlock;
class QTextDocument;

namespace qb {

// Hunspell based spell checking (dictionaries from /usr/share/hunspell).
class SpellChecker
{
public:
    static SpellChecker &instance();
    bool isAvailable() const { return m_handle != nullptr; }
    bool setLanguage(const QString &lang);
    QString language() const { return m_language; }
    QStringList availableLanguages() const;
    // the dictionaries on this computer ("de_DE", "en_US" ...), without loading one
    static QStringList installedDictionaries();
    // 0.104.0 (item 228): the spelling language of a first start: the program's language ("de") when a dictionary for it is
    // installed (the system's variant first, "de_AT", then the main one, "de_DE", then any "de_..."), else en_US as before
    static QString firstStartLanguage(const QString &programLanguage, const QString &systemLocale, const QStringList &installed);
    bool isCorrect(const QString &word);
    QStringList suggestions(const QString &word);
    void addToPersonal(const QString &word);
    // The personal word list (File > Options > Corrections > Spelling, 0.21)
    QStringList personalWords() const;
    void removePersonalWords(const QStringList &words);
    // Windows 0.109.2: every project window is a process of its own and they share the file of the list: what another window changed is
    // taken over (called when a window of this process becomes the active one, and before the list is shown)
    void refreshPersonal();
    void ignore(const QString &word);
    // the program's name and its own terms (outliner, copyholder ...): always correct
    static const QStringList &programWords();

    // attach a highlighter to the document (once)
    static void attach(QTextDocument *doc);
    static void setEnabled(bool on);
    static bool isEnabled();
    // How the texts are shown (File > Options > Corrections > Spelling and Editing, 0.21);
    // display only, nothing of it is stored in the texts.
    struct Display {
        bool ignoreNumbers = true;        // words with digits are not checked
        int underline = 0;                // 0 waves, 1 dots, 2 straight line
        bool plainAnnotations = false;    // inline annotations in the text color (the tint stays)
    };
    static void setDisplay(const Display &d);
    static Display display();
    static void rehighlightAll();
    // The word the spell check looks at in this paragraph's text at pos (pos may also be just
    // after its last letter), without apostrophes at its end; "" when there is none or it is not
    // checked (numbers ...). start: where it begins in the paragraph. The highlighter and the
    // right-click menu both use it (0.64: before, the menu took Qt's word, which ends at a
    // straight apostrophe, so a click on "Kayel's" or "D'Nersun" could find another word).
    static QString checkedWordAt(const QString &paragraph, int pos, int *start);

private:
    enum class PersonalFile { Read, Missing, Unreadable };
    PersonalFile readPersonalFile(QSet<QString> *words, QByteArray *raw) const;
    bool changePersonal(const QSet<QString> &add, const QSet<QString> &remove);
    bool savePersonal(bool lastTry = false);
    void usePersonal(const QSet<QString> &words);
    void forgetMistakes();
    SpellChecker();
    ~SpellChecker();
    void *m_handle = nullptr;
    QString m_language;
    QSet<QString> m_personal;               // as they were added
    QSet<QString> m_personalPlain;          // the same words in the form they are compared in (plainForm)
    QSet<QString> m_unsavedAdded, m_unsavedRemoved; // changes the file does not have yet (it could not be read or written)
    QByteArray m_personalRaw;               // the file as it was last read or written
    QSet<QString> m_ignored;                // in the form they are compared in
    QHash<QString, bool> m_cache;
    QString personalFile() const;
};

// What a text shows beyond its stored formats: the marks of the spell check, zoomed font sizes, link colors that fit the paper.
// It goes into the layout of each paragraph, never into the text, its undo steps or its "modified" flag.
// 0.110.0: a class of its own in place of Qt's QSyntaxHighlighter, whose pass over a document lays the text out again after every
// single paragraph (a text of 4,000 paragraphs took seconds to open, to zoom and to take a word into the dictionary). Here a
// pass sets the formats of all paragraphs first and lays the text out once, and only from the first changed paragraph to the last.
class SpellHighlighter : public QObject
{
    Q_OBJECT
public:
    explicit SpellHighlighter(QTextDocument *doc);
    // the whole document, at once; in the middle of an edit, after it
    void pass();
    // what is shown beyond the stored formats of this paragraph
    static QList<QTextLayout::FormatRange> formatsOf(const QTextBlock &block);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void changed(int from, int removed, int added);
    bool refresh(const QTextBlock &block); // true: its formats are others than before
    void queuePass();
    QPointer<QTextDocument> m_doc;
    bool m_queued = false;    // a pass is on its way
    bool m_afterEdit = false; // ... as soon as the edit that runs has ended
    bool m_inPass = false;
};

} // namespace qb
