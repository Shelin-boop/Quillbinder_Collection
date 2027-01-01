#pragma once
#include "core/Project.h"
#include "text/DirectFormat.h"
#include "text/TextProps.h"

#include <QKeyEvent>
#include <QPointer>
#include <QRegularExpression>
#include <QTextBlock>
#include "text/Tables.h"
#include <QTextEdit>
#include <QTimer>
#include <functional>

class QMenu;
class QTextTable;
class QCompleter;
class QStringListModel;

namespace qb {

// Bold, italic, underline and strikethrough of what is selected (0.40.1), for the
// buttons of the format bar and the commands that switch them. A state is on when
// every selected character has it; without a selection it is the format the next
// typed character gets. (Before, the format in front of the cursor decided: with a
// selection made from right to left, the character before the selection.)
struct ToggleState {
    bool bold = false, italic = false, underline = false, strike = false;
};
// `adjust` may take away from a character's format what its paragraph style brings along.
using FormatAdjust = std::function<QTextCharFormat(const QTextCharFormat &, const QTextBlock &)>;
ToggleState toggleStateOf(const QTextEdit *edit, const FormatAdjust &adjust = {});

// What the format bar shows (0.40.3): what is seen in the editor, including what a style
// brings along, for all of the selection. A value that differs within the selection is
// "mixed": the field stays empty, no button is on. (Before, the buttons showed only what
// was set by hand, and fonts, sizes and paragraphs followed one end of the selection.)
struct BarState {
    ToggleState toggles;
    bool superscript = false, subscript = false;
    QString family;           // empty: mixed
    double size = 0;          // points; 0: mixed
    Qt::Alignment align;      // AlignLeft, AlignHCenter, AlignRight, AlignJustify; empty: mixed
    double lineSpacing = -1;  // factor; 0: not a proportional spacing; -1: mixed
    // 0.115.0: the colors. The text color is always one (a text without a color of its own: the ink of this editor)
    QColor textColor, highlight; // highlight invalid: none
    bool textColorMixed = false, highlightMixed = false;
};

// Rich text editor used everywhere (main editor, combined text sections,
// notes, quick reference, composition mode). Several editors may show the
// same QTextDocument; their line width is kept in sync.
class TextEditor : public QTextEdit
{
    Q_OBJECT
public:
    explicit TextEditor(QWidget *parent = nullptr);
    ~TextEditor() override;

    void setProjectDocument(Project *project, BinderItem *item, QTextDocument *doc, bool isNotes = false);
    // Show an empty private document (the shared one is going away).
    void detachDocument();
    void refreshLiveReadOnly();
    Project *project() const { return m_project; }
    BinderItem *item() const { return m_item; }
    bool isNotes() const { return m_isNotes; }
    // 0.99.0 (Live Sync): the editor of a shared project takes the document's lock at the first key (design 5.2). The window
    // sets one gate for the program: it gets the document's id and whether it is the notes, and answers true when the lock is
    // held (the key goes on) or false when it was asked for: the editor then keeps the keys and types them when lockResult(true)
    // comes, and drops them when lockResult(false) comes or no answer came for 12 s (0.106.2: 1.5 s before; over the internet the
    // answer can take longer, and the window asks again for a few seconds while a Co-Op writer gives the token up). A paste, a drop or an input
    // method text arriving without the lock is refused (the lock is asked for; the writer does it again). Without a gate
    // (the program as it was) nothing changes.
    using LockGate = std::function<bool(const QString &docId, bool notes)>;
    // (one gate per project: windows of several shared projects in one process each have their own)
    static void setLockGate(const Project *project, LockGate gate);
    static bool hasLockGate();
    // 0.100.0 (S-F06): the editors of the project take over the follower's read-only state
    static void refreshLiveReadOnly(const Project *project);
    // every editor that waits for the lock of this document is told the result
    static void lockResult(const Project *project, const QString &docId, bool granted);
    // 0.106.2: whether some editor of the project holds keys that wait for the lock of this document
    static bool holdsKeys(const Project *project, const QString &docId);
    // Android 0.109.2: a text in one piece may go in now; false: a shared document was asked for (keys would wait for it)
    bool mayChangeNow();
    // whether some editor shows this document (text or notes): the window gives its lock up when none does
    static bool shown(const Project *project, const QString &docId);
    // 0.105.0 (item 250, Co-Op): what a watcher's editors show of the writer of a document: the writer's cursor as a blinking mark
    // with the writer's name beside it, and the text it wrote in the last seconds tinted in its color (each piece with its own
    // strength, 0 to 255, as it fades)
    struct CoOpTint {
        int start = 0, length = 0, alpha = 0;
    };
    struct CoOpMark {
        int cursor = -1; // -1: no cursor mark
        QColor color;
        QString name;
        QList<CoOpTint> tints;
        bool isEmpty() const { return cursor < 0 && tints.isEmpty(); }
    };
    static constexpr int kPlateAlpha = 150; // 0.106.2 (item 263): how much of the writer's color the name plate has (of 255)
    void setCoOpMark(const CoOpMark &mark);
    // 0.116.0 (the revision pass): the passages marked there, in the color of their kind; the chosen one stronger. Only shown: the
    // text and its formatting stay as they are
    struct RevisionRange {
        int start = 0, end = 0;
        QColor color;
        bool operator==(const RevisionRange &o) const { return start == o.start && end == o.end && color == o.color; }
    };
    void setRevisionRanges(const QList<RevisionRange> &ranges);
    QList<RevisionRange> revisionRanges() const;
    const CoOpMark &coOpMark() const { return m_coop; }
    static void setCoOpMarks(const Project *project, const QString &docId, const CoOpMark &mark);
    // the editor of the document the writer types in (the one with the focus, else the first one shown); null: none
    static TextEditor *writingEditor(const Project *project, const QString &docId);
    // every editor that shows the document's text scrolls so that the position is in view (the watcher follows the writer); the
    // editor's own cursor and selection stay
    static void revealIn(const Project *project, const QString &docId, int position);
    void revealPosition(int position);
    // notes that start as plain text (0.93.0): no look of the project's text formatting
    bool plainNotes() const { return document() && document()->property("qbPlainNotes").toBool(); }

    // auto height: the editor grows with its text (used inside scroll areas)
    void setAutoHeight(bool on);
    bool autoHeight() const { return m_autoHeight; }
    int availableTextWidth() const;
    void setMaxTextWidth(int w); // fixed width editor column
    void setMinimumTextHeight(int h) { m_minHeight = h; updateHeight(); }

    // Page view. An editor in page mode asks for its document to be laid out
    // on pages; the layout belongs to the document, so every editor on that
    // document then shows the pages (isPaged()).
    void setPageMode(bool on);
    bool pageMode() const { return m_pageMode; }
    bool isPaged() const;
    // combined text: the last sheet ends below the text instead of being a full page.
    void setTrimLastPage(bool on);
    void setPageSurround(const QColor &outside, const QColor &edge);
    // the color of Show Invisibles' marks (0.90.2); invalid = the text color at 45 %
    void setInvisiblesColor(const QColor &c);
    QColor invisiblesColor() const { return m_invisibles; }
    int pageCount() const;        // 0 when not paged
    int pageOfCursor() const;     // 1-based; 0 when not paged
    int pageAt(int position) const;
    void pageLayoutChanged();     // called when the pages of the document changed
    // distance of the text from the left / right edge of the viewport
    int textInsetLeft() const;
    int textInsetRight() const;

    // formatting commands
    // The state of the selection (see ToggleState): byHand = only what was set by hand,
    // not what a paragraph or character style brings along (what the buttons show).
    ToggleState toggleState(bool byHand) const;
    BarState barState() const;
    // set for the whole selection (or what is typed next), whatever it was before
    void setBold(bool on);
    void setItalic(bool on);
    void setUnderline(bool on);
    void setStrike(bool on);
    void toggleBold();
    void toggleItalic();
    void toggleUnderline();
    void toggleStrike();
    void toggleSuperscript();
    // the block at c leaves its list and takes its style's spacing and indent again (0.64.2)
    void leaveList(QTextCursor &c);
    void toggleSubscript();
    void toggleHighlight(const QColor &color = QColor());
    // The color buttons of the format bar (0.17): the selected text gets the
    // color, without a selection the text typed next. Invalid: automatic text
    // color / no highlight.
    void applyTextColor(const QColor &color);
    void applyHighlight(const QColor &color);
    void setParagraphStyle(const QString &style);
    // selection or the word at the cursor; empty = remove the character style
    void setCharacterStyle(const QString &style);
    // paragraph or character style by name; empty = "No Style"
    void applyStyle(const QString &style);
    QString paragraphStyleAtCursor() const;
    bool paragraphStylesMixed() const; // the selected paragraphs have different styles (0.40.3)
    QString characterStyleAtCursor() const;
    void setAlignment(Qt::Alignment a);
    void toggleList(bool numbered);
    void indentList(int delta);
    void clearFormatting();
    void setTextColor(const QColor &c);
    void setFontFamily(const QString &f);
    void setFontSize(double pt);
    void setLineSpacing(double factor);

    // fonts and paragraph formatting set by hand (see text/DirectFormat.h)
    direct::CharSpec charSpecAtCursor() const;
    // members: direct::CharMember bits of the spec to set (the others stay)
    void applyCharSpec(const direct::CharSpec &spec, int members);
    double fontSizeAtCursor() const;      // points, as stored (not zoomed)
    QString fontFamilyAtCursor() const;
    void changeFontSize(double delta);    // points; all sizes of the selection change
    direct::ParaSpec paraSpecAtCursor() const; // all attributes as shown; bits = set by hand
    void applyParaSpec(const direct::ParaSpec &spec);
    void resetParagraphFormatting(int bits = direct::AllPara);
    void changeLeftIndent(double deltaPx);
    void copyFormatting();
    void pasteFormatting();
    static bool hasCopiedFormatting();
    // Edit > Paste with Formatting (0.60.1): text from a word processor or a web page keeps its
    // fonts, sizes, colors and paragraph formatting (Paste keeps them only for text copied in
    // this program or in RTF projects)
    void pasteKeepingFormatting();
    // Edit > Paste and Match Style: the clipboard's plain text in the look of the text at the cursor
    void pasteMatchingStyle();

    // View > Text Editing > Show Invisibles (0.60.1): spaces, tabs, line breaks and paragraph
    // ends are drawn in the main text; only on the screen, never in the text or a print
    static void setShowInvisibles(bool on);
    static bool showInvisibles();

    // notes
    QString addLinkedNote(NoteKind kind, const QString &text = QString()); // returns note id
    void addInlineNote(NoteKind kind);
    void removeNoteAtCursor();
    bool selectNote(const QString &noteId);
    void setNoteText(const QString &noteId, const QString &text);
    void setNoteColor(const QString &noteId, const QColor &color);
    void convertNote(const QString &noteId, NoteKind to);
    void removeNote(const QString &noteId);
    QString noteIdAt(int position) const;
    QString noteText(const QString &noteId) const;
    // Alt+click on a comment or footnote: its text in a small window at the
    // mouse, without opening the inspector. Returns the window (it stores
    // the text when it closes).
    QWidget *showNotePopover(const QString &noteId, const QPoint &globalPos);

    // links / images
    void insertLink(const QString &href, const QString &textIfNoSelection);
    void insertImageFile(const QString &path);
    void editImageSize(QTextCursor imageCursor);
    // tables and pictures (0.62, TextEditorTables.cpp)
    QTextTable *currentTable() const;
    bool insertTableAtCursor(int rows, int columns, const tables::Spec &spec);
    // 0.99.0 (UR-04): Ctrl+Return and Down in the last row leave the table below, Up in the first row above (true: handled)
    bool tableLeaveKey(QKeyEvent *e);
    void tableInsertRows(bool below);
    void tableInsertColumns(bool right);
    void tableRemoveRows();
    void tableRemoveColumns();
    void tableRemove();
    bool canMergeCells() const;
    bool canSplitCell() const;
    void tableMergeCells();
    void tableSplitCell();
    void tableSetCellColor(const QColor &c);   // invalid: the design's color again
    void tableSetSpec(const tables::Spec &spec);
    void editTableProperties();   // the Table Properties window
    void editInsertTable();       // the Insert Table window
    // the picture at the cursor (or just before it); -1: none
    int pictureAtCursor() const;
    // the Picture window: size, position, caption, description
    void editPicture(int imagePos);
    // what the window does, also for the tests
    int setPicture(int imagePos, int width, figures::Position pos, const QString &caption, const QString &description);
    // the cell format the paragraphs of a new table get
    QTextBlockFormat cellBlockFormat() const;
    QString anchorAtCursor() const;

    // search highlight (per view)
    void setSearchHighlights(const QString &term, bool caseSensitive = false);
    // every match of the pattern is highlighted (an invalid pattern: none)
    void setSearchPattern(const QRegularExpression &re);
    QRegularExpression searchPattern() const { return m_searchRe; }
    int searchMatchCount() const { return m_searchCount; }
    // 0.99.0 (item 114): the sentence Read Aloud is reading, marked in the text (length 0: none); scrolls it into view
    void setReadingRange(int start, int length);
    int readingStart() const { return m_readStart; }
    int readingLength() const { return m_readLength; }
    bool findNext(const QString &term, bool backward, bool caseSensitive, bool wholeWord, bool wrap = true);
    bool findNext(const QRegularExpression &re, bool backward, bool wrap = true);
    // 0.108.0 (item 363): the hit a search step went to (marked stronger than the other matches)
    bool hasCurrentHit() const;
    QString currentHitText() const;
    int replaceAll(const QString &term, const QString &with, bool caseSensitive, bool wholeWord);

    static void setRevisionLevel(int level);
    static int revisionLevel();

    QString wordUnderCursor(QTextCursor *wordCursor = nullptr) const;
    // The cursor is being moved by the mouse (a click, a drag, a right-click): the view
    // around the editor scrolls only when the cursor is out of sight, never by a margin
    // (0.40.2: a click or right-click near the edge of the view made it jump).
    bool cursorMovedByMouse() const { return m_mouseMoving > 0; }
    // 0.113.0 (Live Sync): the document is just being read again (DocumentStore::reload(): emptied and filled). The cursor, the selection
    // and the view go back to their place when that is done; what happens to them meanwhile is no move of the writer's.
    bool isReadAgain() const { return m_place.kept; }
    // Where the place `position` of the text `before` is in the text `after`: at the same word, also when something was put in or taken
    // out before it. (Both as DocumentStore::rawText() gives them.)
    static int samePlace(const QString &before, const QString &after, int position);

    // ---- scriptwriting (ui/ScriptEditing.cpp)
    // The document is a script (script mode) and this editor shows its text:
    // Tab and Enter move between the elements of the script format.
    bool scriptActive() const;
    QString scriptElementAtCursor() const;          // "" = general text
    void setScriptElement(const QString &element);  // "" = general text; the paragraphs of the selection
    // The list of elements at the cursor; the letter of an element chooses it.
    QMenu *scriptElementsMenu();
    void showScriptElementsMenu();
    // What Tab and Enter do at the cursor (for the footer bar; "" = nothing special).
    QString scriptTabHint() const;
    QString scriptEnterHint() const;
    // Auto-completion: the texts offered at the cursor, and taking one.
    QStringList scriptCompletions(bool evenIfEmpty = false) const;
    void acceptScriptCompletion(const QString &text);
    bool scriptCompletionVisible() const;

signals:
    void focused(qb::TextEditor *editor);
    void navigateBeyond(qb::TextEditor *editor, bool down); // arrow keys past first/last line
    void pageRequest(qb::TextEditor *editor, bool down);
    void linkActivated(const QString &href);
    void noteClicked(const QString &noteId);
    void heightChanged();
    void splitRequested(qb::TextEditor *editor, bool selectionAsTitle);
    void documentLinkDropped(qb::TextEditor *editor, const QString &itemId);
    // the element at the cursor changed without the cursor moving
    void scriptElementChanged(qb::TextEditor *editor);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
    QMimeData *createMimeDataFromSelection() const override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void changeEvent(QEvent *e) override;
    void setPaperProperty(QTextDocument *doc);

private:
    void updateHeight();
    void paintSheets(QPaintEvent *e);
    void paintInvisibles(QPaintEvent *e);
    void mergeFormat(const QTextCharFormat &fmt);
    bool isRtfProject() const;
    QList<QTextBlock> selectedBlocks() const;
    QTextCursor noteCursor(const QString &noteId) const;
    void smartTyping(QKeyEvent *e, bool *handled);
    void correctWordBefore(QKeyEvent *e);
    bool makeDocumentLink();
    void updateSearchSelections();
    struct ScriptPiece;
    bool scriptKeyPress(QKeyEvent *e);
    void scriptAfterKey(QKeyEvent *e);
    void scriptNewParagraph(const QString &element);
    bool scriptPiece(ScriptPiece *out) const;
    void updateScriptCompletion(bool evenIfEmpty);
    void hideScriptCompletion();

    bool needsLock(bool notesOnly = false);
    void replayHeldKeys(bool granted);
    QList<QKeyEvent *> m_heldKeys;
    QTimer *m_heldTimer = nullptr;
    bool m_replaying = false;
    QPointer<Project> m_project;
    QTextDocument *m_placeholder = nullptr;
    BinderItem *m_item = nullptr;
    bool m_isNotes = false;
    bool m_autoHeight = false;
    int m_minHeight = 0;
    int m_maxTextWidth = 0;
    bool m_pageMode = false;
    bool m_trimLastPage = false;
    bool m_healQueued = false;
    QColor m_pageOutside, m_pageEdge;
    QColor m_invisibles;
    QRegularExpression m_searchRe;
    bool m_searchOn = false;
    int m_searchCount = 0;
    QTextCursor m_hit; // 0.108.0 (item 363): the hit Find Next or a search step went to, marked stronger than the others
    int m_readStart = -1, m_readLength = 0;
    QList<QTextEdit::ExtraSelection> m_revision; // 0.116.0: (they move with the text by themselves)
    CoOpMark m_coop;              // 0.105.0 (item 250)
    QTimer *m_coopBlink = nullptr;
    bool m_coopBlinkOn = true;
    void paintCoOp(QPaintEvent *e);
    int m_mouseMoving = 0;   // see cursorMovedByMouse()
    struct Place {
        bool kept = false;
        QString text;
        int anchor = 0, position = 0, scroll = 0;
    } m_place;               // see isReadAgain()
    void keepPlace();
    void backToPlace();
    QCompleter *m_scriptCompleter = nullptr;
    QStringListModel *m_scriptModel = nullptr;
    bool m_pasteKeepAll = false;   // pasteKeepingFormatting() is at work
    static int s_revision;
    static bool s_invisibles;
};

// Lets the main window add entries to every editor's context menu.
void setTextEditorContextHook(std::function<void(TextEditor *, QMenu *, const QPoint &)> f);

// Keeps all editors that show the same document at one line width.
namespace widths {
void registerEditor(TextEditor *e);
void unregisterEditor(TextEditor *e);
void update(QTextDocument *doc);
} // namespace widths

} // namespace qb
