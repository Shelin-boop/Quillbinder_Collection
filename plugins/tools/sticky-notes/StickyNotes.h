#pragma once
// Sticky Notes (item 170): notes at the left or right edge of the editor, a part of the program (a writing tool of interface
// 1.5; packaging/builtin-addons.txt). Made anew from the add-on Sticky Notes 1.2.1, whose author gave its function to the
// project: the same use (place a note with a click, its scope, a note that follows a place in the text, the list), with the
// program's hooks instead of widget names and timers, the project's own files for the project's notes, the program's look and
// languages, and a tap on a tablet.
//
// Where things are: NoteModel.h (a note, its file, the place in the text, the old add-on's notes). This file: the cards on the
// editor, the placing, the list window. The program tells it when the editor changed (ToolHost::events, editorChanged); there
// is no timer that asks, and no filter on the program's events.
#include "NoteModel.h"
#include "tools/ToolApi.h"

#include <QFrame>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTextCursor>
#include <QTimer>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QTextDocument;
class QToolButton;

namespace qb {
namespace stickynotes {

// One note on the editor: a small preview (collapsed) or the note to write in (open). Its object name is "stickyNote", its
// property "noteId" the note's id (the suite finds it so).
class Card : public QFrame
{
    Q_OBJECT
public:
    Card(QWidget *parent, const Note &note, bool marker = false);
    QString noteId() const { return m_id; }
    void setNote(const Note &note);          // text and color (not while the writer types in it)
    QString text() const;
    int color() const { return m_color; }
    void setColor(int color);
    bool isOpen() const { return m_open; }
    void setOpen(bool open);
    void refreshLook() { applyLook(); } // after a change of the theme (light, dark)
    bool hovered() const { return m_hover; }
    bool hasFocusInside() const;
    void focusText();
    QPlainTextEdit *editor() const { return m_edit; }
    QToolButton *placementButton() const { return m_place; }
    QToolButton *deleteButton() const { return m_delete; }

signals:
    void textEdited();
    void colorChosen(int color);
    void placementRequested();
    void deleteRequested();
    void hoverChanged();
    void openRequested();   // a click or a tap on the preview

protected:
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void applyLook();
    void updatePreview();
    QString m_id;
    QLabel *m_preview;
    QWidget *m_controls;
    QPlainTextEdit *m_edit;
    QToolButton *m_place;
    QToolButton *m_delete;
    QList<QToolButton *> m_swatches;
    int m_color = 0;
    bool m_open = false;
    bool m_hover = false;
    bool m_marker = false;
};

// The placing: a layer over the active editor's view. The marker follows the pointer at the nearer edge; a click (a tap)
// places the note, Esc, a right-click or a click elsewhere cancels. Object name "stickyNotePlacing".
class Placer : public QWidget
{
    Q_OBJECT
public:
    Placer(QWidget *area, const QRect &where, const QRect &paper);
    void setPlace(const QRect &where, const QRect &paper);
    // the marker at `point` (area's coordinates); for the suite and the first show
    void moveMarker(const QPoint &point);
    QRect markerGeometry() const;

signals:
    void placed(const QPoint &areaPoint);
    void cancelled();

protected:
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;

private:
    QRect m_paper;
    Card *m_marker;
    bool m_done = false;
};

class StickyNotes : public QObject, public tools::ToolInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QB_TOOL_IID)
    Q_INTERFACES(qb::tools::ToolInterface)
public:
    QString id() const override { return QStringLiteral("sticky-notes"); }
    QString name() const override;
    QString version() const override { return QStringLiteral("2.0"); }
    QList<tools::Command> commands() const override;
    void setHost(tools::ToolHost *host) override;
    void run(const QString &commandKey) override;
    QString optionsPage() const override { return QString(); }
    tools::OptionsSection *createOptions(QWidget *) override { return nullptr; }
    void shutdown() override;
    int openWindows() const override { return 0; }

    // ---- what the suite asks (through QMetaObject::invokeMethod; the suite links no part of the plug-in)
    // the notes as JSON (id -> note), the ids of the notes shown, a note placed without the mouse and the scope question
    Q_INVOKABLE QString notesJson() const;
    Q_INVOKABLE QStringList shownIds() const;
    Q_INVOKABLE QString placeNote(int areaX, int areaY, const QString &scope);
    Q_INVOKABLE bool setNoteText(const QString &id, const QString &text);
    Q_INVOKABLE bool setNoteScope(const QString &id, const QString &scope, bool right, double height);
    Q_INVOKABLE bool removeNote(const QString &id);
    Q_INVOKABLE void flush();
    Q_INVOKABLE void takeOver(); // the old add-on's notes (as at a start, and for the project open now)

private slots:
    void onProjectChanged();
    void onProjectClosing();
    void onEditorChanged();
    void onProjectDataChanged(const QString &toolId);

private:
    void startPlacing();
    void cancelPlacing();
    QString createAt(const QPoint &areaPoint, int scopeChoice);   // -1: ask; else a Scope
    bool askPlacement(Note &note, bool creating, bool textPossible);
    // a new note: what it belongs to, as a small menu at the place clicked (object name "stickyNoteScopeMenu")
    bool askScope(Note &note, bool textPossible, const QPoint &globalPos);
    void showList();
    void setShown(bool on);

    void loadProgramNotes();
    void loadProjectNotes();
    void takeOverOldNotes(bool programNotes);
    bool store(const QString &id);         // writes the note where its scope keeps it
    bool unstore(const Note &note);        // removes it from there
    void markDirty(const QString &id);
    void writeDirty();

    bool isShownNow(const Note &note) const;
    void syncCards();
    void layoutCards();
    void resolveAnchors();
    void recordAnchors(bool save);
    void cardOpened(const QString &id);
    void choosePlacement(const QString &id);
    void deleteNote(const QString &id);
    bool confirmDelete(QWidget *parent);
    void goTo(const QString &id, const QString &firstDocument);
    QRect noteRoom(const tools::EditorView &v) const;
    int unit() const;                      // the size the cards are measured in: the program's line height

    tools::ToolHost *m_host = nullptr;
    QHash<QString, Note> m_notes;          // the program's notes and those of the open project
    QHash<QString, QPointer<Card>> m_cards;
    QHash<QString, QTextCursor> m_anchors; // text notes of the document shown: their place (null: not found)
    QSet<QString> m_dirty;
    QString m_doc;                         // the document the anchors belong to
    QPointer<QTextDocument> m_textDoc;
    QMetaObject::Connection m_textChanges; // the shown document's changes: its text notes' places follow at once
    QPointer<Placer> m_placer;
    QPointer<QCheckBox> m_askBox;          // the open list window's "Ask before a note is deleted"
    QPointer<QWidget> m_area;
    QTimer m_saveTimer;
    QTimer m_anchorTimer;
    QString m_projectFile;
    QString m_openId;                      // the note opened by a click or a tap (stays open while it has the focus)
    bool m_shown = true;
    bool m_active = false;                 // the program has interface 1.5
    bool m_toldStoreError = false;
    int m_dark = -1;                       // the theme the cards were colored for (-1: none yet)
};

} // namespace stickynotes
} // namespace qb
