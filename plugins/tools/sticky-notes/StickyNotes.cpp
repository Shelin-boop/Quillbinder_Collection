#include "StickyNotes.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEnterEvent>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTabWidget>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>

namespace qb {
namespace stickynotes {

namespace {

const QString kNew = QStringLiteral("sticky-notes.new");
const QString kShow = QStringLiteral("sticky-notes.show");
const QString kList = QStringLiteral("sticky-notes.list");
constexpr int kEdge = 4;

// the five backgrounds: a light one for light themes (dark ink) and a deep one for dark themes (light ink)
struct Swatch {
    const char *light;
    const char *dark;
};
const Swatch kSwatch[kColors] = {{"#fff0a8", "#6b5d1e"}, {"#ffc9d8", "#6e3346"}, {"#c5e9ff", "#24506b"},
                                 {"#cfefbc", "#355a26"}, {"#e4d3ff", "#4d3a70"}};

bool darkTheme()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

QColor paperOf(int color)
{
    const Swatch &s = kSwatch[qBound(0, color, kColors - 1)];
    return QColor(QLatin1String(darkTheme() ? s.dark : s.light));
}

QColor ink()
{
    return darkTheme() ? QColor(0xf2, 0xf2, 0xf2) : QColor(0x2b, 0x23, 0x1a);
}

QString colorName(int i)
{
    switch (i) {
    case 0: return Card::tr("Yellow");
    case 1: return Card::tr("Pink");
    case 2: return Card::tr("Blue");
    case 3: return Card::tr("Green");
    default: return Card::tr("Purple");
    }
}

int lineUnit()
{
    return qMax(12, QFontMetrics(QApplication::font()).height());
}

QSize thumbSize()
{
    const int u = lineUnit();
    return QSize(qRound(4.5 * u), 3 * u);
}

} // namespace

// ------------------------------------------------------------------ Card

Card::Card(QWidget *parent, const Note &note, bool marker) : QFrame(parent), m_id(note.id), m_marker(marker)
{
    setObjectName(marker ? QStringLiteral("stickyNotePlacingMarker") : QStringLiteral("stickyNote"));
    setProperty("noteId", note.id);
    setAttribute(Qt::WA_StyledBackground, true);
    if (marker)
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 5, 6, 5);
    lay->setSpacing(4);
    m_preview = new QLabel(this);
    m_preview->setObjectName(QStringLiteral("stickyNotePreview"));
    m_preview->setWordWrap(true);
    m_preview->setTextFormat(Qt::PlainText);
    m_preview->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_preview->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lay->addWidget(m_preview, 1);
    m_edit = new QPlainTextEdit(this);
    m_edit->setObjectName(QStringLiteral("stickyNoteText"));
    m_edit->setFrameShape(QFrame::NoFrame);
    m_edit->setPlaceholderText(tr("Write a note…"));
    m_edit->setAccessibleName(tr("Sticky note"));
    m_edit->setPlainText(note.text);
    lay->addWidget(m_edit, 1);
    m_controls = new QWidget(this);
    auto *row = new QHBoxLayout(m_controls);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(3);
    for (int i = 0; i < kColors; ++i) {
        auto *b = new QToolButton(m_controls);
        b->setObjectName(QStringLiteral("stickyNoteColor%1").arg(i));
        b->setToolTip(colorName(i));
        b->setAccessibleName(colorName(i));
        b->setFocusPolicy(Qt::TabFocus);
        connect(b, &QToolButton::clicked, this, [this, i] {
            setColor(i);
            emit colorChosen(i);
        });
        m_swatches << b;
        row->addWidget(b);
    }
    row->addStretch(1);
    m_place = new QToolButton(m_controls);
    m_place->setObjectName(QStringLiteral("stickyNotePlacement"));
    m_place->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
    m_place->setToolTip(tr("Where the note belongs and where it sits"));
    m_place->setAccessibleName(m_place->toolTip());
    m_place->setAutoRaise(true);
    m_delete = new QToolButton(m_controls);
    m_delete->setObjectName(QStringLiteral("stickyNoteDelete"));
    m_delete->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete")));
    m_delete->setToolTip(tr("Delete the note"));
    m_delete->setAccessibleName(m_delete->toolTip());
    m_delete->setAutoRaise(true);
    row->addWidget(m_place);
    row->addWidget(m_delete);
    lay->addWidget(m_controls);
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] {
        updatePreview();
        emit textEdited();
    });
    connect(m_place, &QToolButton::clicked, this, &Card::placementRequested);
    connect(m_delete, &QToolButton::clicked, this, &Card::deleteRequested);
    m_color = qBound(0, note.color, kColors - 1);
    m_edit->hide();
    m_controls->hide();
    updatePreview();
    applyLook();
}

void Card::setNote(const Note &note)
{
    if (m_edit->toPlainText() != note.text) {
        const QSignalBlocker block(m_edit);
        m_edit->setPlainText(note.text);
        updatePreview();
    }
    if (m_color != note.color)
        setColor(note.color);
}

QString Card::text() const
{
    return m_edit->toPlainText();
}

void Card::setColor(int color)
{
    m_color = qBound(0, color, kColors - 1);
    applyLook();
}

void Card::setOpen(bool open)
{
    if (m_open == open)
        return;
    m_open = open;
    setProperty("open", open);
    m_preview->setVisible(!open);
    m_edit->setVisible(open);
    m_controls->setVisible(open);
}

bool Card::hasFocusInside() const
{
    QWidget *f = QApplication::focusWidget();
    return f && (f == this || isAncestorOf(f));
}

void Card::focusText()
{
    m_edit->setFocus(Qt::OtherFocusReason);
    QTextCursor c = m_edit->textCursor();
    c.movePosition(QTextCursor::End);
    m_edit->setTextCursor(c);
}

void Card::enterEvent(QEnterEvent *e)
{
    m_hover = true;
    emit hoverChanged();
    QFrame::enterEvent(e);
}

void Card::leaveEvent(QEvent *e)
{
    m_hover = false;
    emit hoverChanged();
    QFrame::leaveEvent(e);
}

void Card::mousePressEvent(QMouseEvent *e)
{
    // a click, or a tap on a tablet (which has no pointer that rests), opens the note
    if (!m_open && e->button() == Qt::LeftButton) {
        e->accept();
        emit openRequested();
        return;
    }
    QFrame::mousePressEvent(e);
}

void Card::changeEvent(QEvent *e)
{
    QFrame::changeEvent(e);
    if (e->type() == QEvent::PaletteChange || e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange)
        QTimer::singleShot(0, this, [this] { applyLook(); }); // (after the change: the style sheet below changes the palette too)
}

void Card::applyLook()
{
    const QColor bg = paperOf(m_color), fg = ink();
    const QColor border = darkTheme() ? bg.lighter(160) : bg.darker(135);
    const QString sheet = QStringLiteral("QFrame#%1 { background: %2; border: 1px solid %3; border-radius: 6px; }"
                                         " QLabel, QPlainTextEdit { color: %4; background: transparent; border: 0; }")
                              .arg(objectName(), bg.name(), border.name(), fg.name());
    if (styleSheet() != sheet)
        setStyleSheet(sheet);
    // the preview a little smaller than the program's text, never below 8 points
    QFont f = QApplication::font();
    if (f.pointSizeF() > 0)
        f.setPointSizeF(qMax(8.0, f.pointSizeF() * 0.9));
    m_preview->setFont(f);
    const int side = qMax(16, QFontMetrics(QApplication::font()).height());
    for (int i = 0; i < m_swatches.size(); ++i) {
        QToolButton *b = m_swatches.at(i);
        b->setFixedSize(side, side);
        const QColor ring = i == m_color ? fg : (darkTheme() ? paperOf(i).lighter(160) : paperOf(i).darker(135));
        b->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: %2px solid %3; border-radius: 4px; }")
                             .arg(paperOf(i).name())
                             .arg(i == m_color ? 2 : 1)
                             .arg(ring.name()));
        b->setChecked(i == m_color);
    }
}

void Card::updatePreview()
{
    const QString t = m_edit->toPlainText().trimmed();
    if (m_marker)
        m_preview->setText(tr("New note"));
    else
        m_preview->setText(t.isEmpty() ? tr("Empty note") : t);
}

// ------------------------------------------------------------------ Placer

Placer::Placer(QWidget *area, const QRect &where, const QRect &paper) : QWidget(area)
{
    setObjectName(QStringLiteral("stickyNotePlacing"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    m_marker = new Card(this, Note(), true);
    m_marker->resize(thumbSize());
    setPlace(where, paper);
    show();
    raise();
    setFocus(Qt::OtherFocusReason);
}

void Placer::setPlace(const QRect &where, const QRect &paper)
{
    setGeometry(where);
    m_paper = paper.isValid() ? paper.translated(-where.topLeft()) : QRect(width() / 3, 0, width() / 3, height());
}

void Placer::moveMarker(const QPoint &areaPoint)
{
    const QPoint p = areaPoint - pos();
    const QSize t = m_marker->size();
    const bool right = p.x() >= width() / 2;
    const int start = right ? m_paper.right() + 1 : kEdge;
    const int end = right ? width() - kEdge : m_paper.left();
    const int x = qBound(kEdge, start + (end - start - t.width()) / 2, qMax(kEdge, width() - t.width() - kEdge));
    const int y = qBound(kEdge, p.y() - t.height() / 2, qMax(kEdge, height() - t.height() - kEdge));
    m_marker->move(x, y);
    m_marker->show();
}

QRect Placer::markerGeometry() const
{
    return m_marker->geometry().translated(pos());
}

void Placer::mouseMoveEvent(QMouseEvent *e)
{
    moveMarker(pos() + e->position().toPoint());
}

void Placer::mousePressEvent(QMouseEvent *e)
{
    e->accept();
    if (m_done)
        return;
    m_done = true;
    if (e->button() == Qt::LeftButton)
        emit placed(pos() + e->position().toPoint());
    else
        emit cancelled();
}

void Placer::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape && !m_done) {
        m_done = true;
        e->accept();
        emit cancelled();
        return;
    }
    QWidget::keyPressEvent(e);
}

void Placer::focusOutEvent(QFocusEvent *e)
{
    QWidget::focusOutEvent(e);
    // a click elsewhere (the binder, a menu that ran a command) ends the placing; a menu that only opens does not
    if (!m_done && e->reason() != Qt::PopupFocusReason) {
        m_done = true;
        emit cancelled();
    }
}

// ------------------------------------------------------------------ StickyNotes

QString StickyNotes::name() const
{
    return tr("Sticky Notes");
}

QList<tools::Command> StickyNotes::commands() const
{
    return {{kNew, tr("Stic&ky Note…"), QStringLiteral("insert"), QStringLiteral("Ctrl+Alt+J"), QStringLiteral("qb-sticky-note"),
             tr("Place a sticky note beside the text"), true, false},
            // (the notes are shown beside an editor, which needs a project; the list too, so that its Open Document can act)
            {kShow, tr("Show Sticky Notes"), QStringLiteral("view"), QString(), QString(),
             tr("Show or hide the sticky notes beside the text"), true, false},
            {kList, tr("Stic&ky Notes…"), QStringLiteral("window"), QString(), QStringLiteral("qb-sticky-notes-list"),
             tr("The sticky notes of the program and of this project"), true, false}};
}

void StickyNotes::setHost(tools::ToolHost *host)
{
    m_host = host;
    m_active = host && host->apiVersion() >= 150;
    if (!m_active)
        return; // a program before interface 1.5 has none of the hooks: the part does nothing there
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(700);
    connect(&m_saveTimer, &QTimer::timeout, this, &StickyNotes::writeDirty);
    m_anchorTimer.setSingleShot(true);
    m_anchorTimer.setInterval(1500);
    connect(&m_anchorTimer, &QTimer::timeout, this, [this] { recordAnchors(true); });
    QObject *ev = host->events();
    connect(ev, SIGNAL(projectChanged()), this, SLOT(onProjectChanged()));
    connect(ev, SIGNAL(projectClosing()), this, SLOT(onProjectClosing()));
    connect(ev, SIGNAL(editorChanged()), this, SLOT(onEditorChanged()));
    connect(ev, SIGNAL(projectDataChanged(QString)), this, SLOT(onProjectDataChanged(QString)));
    // a note opened by a click stays open while it has the focus: a click or a tap elsewhere closes it
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *) {
        if (!m_cards.isEmpty())
            layoutCards();
    });
    host->addEditorButton(kNew);
    host->addEditorButton(kList);
    m_shown = host->setting(id(), QStringLiteral("shown"), true).toBool();
    loadProgramNotes();
    // (the window's commands and lines exist after the tools are attached)
    QTimer::singleShot(0, this, [this] {
        m_host->setCommandState(kShow, m_shown, QString(), QString());
        takeOverOldNotes(true);
    });
}

void StickyNotes::run(const QString &commandKey)
{
    if (!m_active)
        return;
    if (commandKey == kNew)
        startPlacing();
    else if (commandKey == kShow)
        setShown(!m_shown);
    else if (commandKey == kList)
        showList();
}

void StickyNotes::shutdown()
{
    if (!m_active)
        return;
    cancelPlacing();
    recordAnchors(false);
    writeDirty();
}

void StickyNotes::setShown(bool on)
{
    m_shown = on;
    m_host->setSetting(id(), QStringLiteral("shown"), on);
    m_host->setCommandState(kShow, on, QString(), QString());
    if (!on)
        cancelPlacing();
    layoutCards();
}

int StickyNotes::unit() const
{
    return lineUnit();
}

QRect StickyNotes::noteRoom(const tools::EditorView &v) const
{
    return v.viewport.isValid() ? v.viewport : v.pane;
}

// ---- placing

void StickyNotes::startPlacing()
{
    if (m_placer) { // the command again ends the placing
        cancelPlacing();
        return;
    }
    const tools::EditorView v = m_host->editorView();
    const QRect room = noteRoom(v);
    if (!v.area || room.width() < 6 * unit() || room.height() < 3 * unit()) {
        m_host->showMessage(tr("A sticky note needs an editor with some room: show a text, a corkboard or an outliner."), 0);
        return;
    }
    m_area = v.area;
    m_placer = new Placer(v.area, room, v.paper);
    connect(m_placer, &Placer::placed, this, [this](const QPoint &p) {
        cancelPlacing();
        QTimer::singleShot(0, this, [this, p] { createAt(p, -1); });
    });
    connect(m_placer, &Placer::cancelled, this, &StickyNotes::cancelPlacing);
    const QPoint mouse = v.area->mapFromGlobal(QCursor::pos());
    m_placer->moveMarker(room.contains(mouse) ? mouse : QPoint(room.right(), room.center().y()));
    layoutCards();
}

void StickyNotes::cancelPlacing()
{
    if (!m_placer)
        return;
    m_placer->hide();
    m_placer->deleteLater();
    m_placer.clear();
}

QString StickyNotes::createAt(const QPoint &point, int scopeChoice)
{
    const tools::EditorView v = m_host->editorView();
    const QRect room = noteRoom(v);
    if (!v.area || !room.isValid())
        return QString();
    m_area = v.area;
    Note n;
    n.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    n.right = point.x() >= room.center().x();
    const int th = thumbSize().height();
    const int span = qMax(1, room.height() - th - 2 * kEdge);
    n.height = qBound(0.0, 100.0 * (point.y() - th / 2 - room.top() - kEdge) / span, 100.0);
    n.document = v.documentId;
    n.scope = !v.documentId.isEmpty() ? Scope::File : (m_host->hasProject() ? Scope::Project : Scope::Program);
    n.color = m_host->setting(id(), QStringLiteral("lastColor"), 0).toInt();
    n.modified = QDateTime::currentDateTimeUtc();
    // "a place in the text": the start of the line beside the click
    int textPos = -1;
    if (v.text && !v.documentId.isEmpty()) {
        QWidget *vp = v.text->viewport();
        const QPoint inText = vp->mapFrom(v.area, point);
        textPos = v.text->cursorForPosition(QPoint(0, qBound(0, inText.y(), qMax(0, vp->height() - 1)))).position();
    }
    if (scopeChoice < 0) {
        if (!askScope(n, textPos >= 0, v.area->mapToGlobal(point)))
            return QString();
    } else {
        n.scope = Scope(scopeChoice);
    }
    if (n.scope == Scope::Text && textPos < 0)
        n.scope = v.documentId.isEmpty() ? Scope::Project : Scope::File;
    if (n.scope == Scope::Project && !m_host->hasProject())
        n.scope = Scope::Program;
    if (n.scope == Scope::Text)
        recordAnchor(n, v.text->document()->toPlainText(), textPos);
    if (n.scope == Scope::Project || n.scope == Scope::Program)
        n.document.clear();
    m_notes.insert(n.id, n);
    if (!store(n.id)) {
        m_notes.remove(n.id);
        return QString();
    }
    if (!m_shown)
        setShown(true);
    syncCards();
    resolveAnchors();
    if (Card *card = m_cards.value(n.id)) {
        m_openId = n.id;
        card->setOpen(true); // (open first: the text field takes the focus only while it is shown)
        card->focusText();
        layoutCards();
        // (after the scope question the window gives the focus back to where it was: the note takes it again)
        QPointer<Card> keep(card);
        QTimer::singleShot(0, this, [this, keep] {
            if (keep) {
                keep->setOpen(true);
                keep->focusText();
                layoutCards();
            }
        });
    }
    layoutCards();
    return n.id;
}

bool StickyNotes::askPlacement(Note &note, bool creating, bool textPossible)
{
    const tools::EditorView v = m_host->editorView();
    QDialog dlg(v.area ? v.area->window() : m_host->window());
    dlg.setObjectName(QStringLiteral("stickyNotePlacementDialog"));
    dlg.setWindowTitle(creating ? tr("New Sticky Note") : tr("Sticky Note"));
    auto *form = new QFormLayout(&dlg);
    auto *scope = new QComboBox(&dlg);
    scope->setObjectName(QStringLiteral("stickyNoteScope"));
    QList<Scope> choices;
    auto add = [&](Scope s, const QString &label) {
        choices << s;
        scope->addItem(label);
    };
    if (!v.documentId.isEmpty() || note.scope == Scope::File)
        add(Scope::File, tr("This document"));
    if (m_host->hasProject())
        add(Scope::Project, tr("The whole project"));
    add(Scope::Program, tr("The program (every project)"));
    if (textPossible || note.scope == Scope::Text)
        add(Scope::Text, tr("A place in the text (the note follows it)"));
    scope->setCurrentIndex(qMax(0, int(choices.indexOf(note.scope))));
    form->addRow(tr("Belongs to:"), scope);
    QComboBox *side = nullptr;
    QSlider *height = nullptr;
    if (!creating) {
        side = new QComboBox(&dlg);
        side->setObjectName(QStringLiteral("stickyNoteSide"));
        side->addItems({tr("Left edge"), tr("Right edge")});
        side->setCurrentIndex(note.right ? 1 : 0);
        form->addRow(tr("Side:"), side);
        height = new QSlider(Qt::Horizontal, &dlg);
        height->setObjectName(QStringLiteral("stickyNoteHeight"));
        height->setRange(0, 100);
        height->setValue(qRound(note.height));
        height->setToolTip(tr("From the top of the editor (0 %) to its bottom (100 %)"));
        form->addRow(tr("Height:"), height);
        auto update = [scope, height, &choices] { height->setEnabled(choices.value(scope->currentIndex()) != Scope::Text); };
        connect(scope, &QComboBox::currentIndexChanged, &dlg, update);
        update();
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    note.scope = choices.value(scope->currentIndex(), note.scope);
    if (side)
        note.right = side->currentIndex() == 1;
    if (height && note.scope != Scope::Text)
        note.height = height->value();
    return true;
}

bool StickyNotes::askScope(Note &note, bool textPossible, const QPoint &globalPos)
{
    const tools::EditorView v = m_host->editorView();
    QMenu menu(v.area ? v.area->window() : m_host->window());
    menu.setObjectName(QStringLiteral("stickyNoteScopeMenu"));
    menu.addSection(tr("Belongs to:"));
    auto add = [&](Scope s, const QString &label) {
        QAction *a = menu.addAction(label);
        a->setData(int(s));
        if (s == note.scope)
            menu.setActiveAction(a);
    };
    if (!v.documentId.isEmpty())
        add(Scope::File, tr("This document"));
    if (m_host->hasProject())
        add(Scope::Project, tr("The whole project"));
    add(Scope::Program, tr("The program (every project)"));
    if (textPossible)
        add(Scope::Text, tr("A place in the text (the note follows it)"));
    // (a menu, not a window: a tap chooses, and the focus stays in the main window, so the new note takes it at once)
    QAction *chosen = menu.exec(globalPos);
    if (!chosen || !chosen->data().isValid())
        return false;
    note.scope = Scope(chosen->data().toInt());
    return true;
}

void StickyNotes::choosePlacement(const QString &noteId)
{
    if (!m_notes.contains(noteId))
        return;
    Note n = m_notes.value(noteId);
    const tools::EditorView v = m_host->editorView();
    if (Card *card = m_cards.value(noteId))
        card->setProperty("dialogOpen", true);
    const bool ok = askPlacement(n, false, v.text && !v.documentId.isEmpty());
    if (Card *card = m_cards.value(noteId))
        card->setProperty("dialogOpen", false);
    if (!ok)
        return;
    setNoteScope(noteId, scopeKey(n.scope), n.right, n.height);
}

bool StickyNotes::setNoteScope(const QString &noteId, const QString &scopeName, bool right, double height)
{
    if (!m_notes.contains(noteId))
        return false;
    bool known = false;
    const Scope scope = scopeFromKey(scopeName, &known);
    if (!known)
        return false;
    const Note before = m_notes.value(noteId);
    Note n = before;
    const tools::EditorView v = m_host->editorView();
    n.scope = scope;
    n.right = right;
    n.height = qBound(0.0, height, 100.0);
    if (n.scope == Scope::Text && before.scope != Scope::Text) {
        if (!v.text || v.documentId.isEmpty())
            return false;
        n.document = v.documentId;
        recordAnchor(n, v.text->document()->toPlainText(), v.text->textCursor().selectionStart());
    }
    if (n.scope == Scope::File && n.document.isEmpty())
        n.document = v.documentId;
    if (n.scope == Scope::File && n.document.isEmpty())
        return false;
    if ((n.scope == Scope::Project || n.scope == Scope::Text || n.scope == Scope::File) && !m_host->hasProject())
        return false;
    if (n.scope == Scope::Project || n.scope == Scope::Program)
        n.document.clear();
    if (n.sameContent(before))
        return true;
    n.modified = QDateTime::currentDateTimeUtc();
    m_notes[noteId] = n;
    m_dirty.remove(noteId);
    if ((before.scope == Scope::Program) != (n.scope == Scope::Program))
        unstore(before);
    const bool ok = store(noteId);
    m_anchors.remove(noteId);
    syncCards();
    resolveAnchors();
    layoutCards();
    return ok;
}

// ---- the notes and where they are kept

void StickyNotes::loadProgramNotes()
{
    for (auto it = m_notes.begin(); it != m_notes.end();)
        it = it->scope == Scope::Program ? m_notes.erase(it) : std::next(it);
    const QJsonObject all = QJsonDocument::fromJson(m_host->setting(id(), QStringLiteral("programNotes")).toString().toUtf8()).object();
    for (auto it = all.begin(); it != all.end(); ++it) {
        bool ok = false;
        const Note n = Note::fromJson(it.value().toObject(), &ok);
        if (ok && n.id == it.key() && n.scope == Scope::Program)
            m_notes.insert(n.id, n);
    }
}

void StickyNotes::loadProjectNotes()
{
    QHash<QString, Note> kept;
    for (auto it = m_notes.begin(); it != m_notes.end();)
        if (it->scope != Scope::Program) {
            kept.insert(it.key(), it.value());
            it = m_notes.erase(it);
        } else {
            ++it;
        }
    if (!m_host->hasProject())
        return;
    for (const QString &name : m_host->projectDataNames(id())) {
        bool ok = false;
        const Note n = Note::fromJson(QJsonDocument::fromJson(m_host->projectData(id(), name)).object(), &ok);
        if (!ok || n.id != name || n.scope == Scope::Program)
            continue;
        // a note the writer types in right now keeps the text being typed (it is written in a moment)
        if (Card *card = m_cards.value(n.id); card && card->hasFocusInside() && kept.contains(n.id)) {
            m_notes.insert(n.id, kept.value(n.id));
            continue;
        }
        m_notes.insert(n.id, n);
    }
}

void StickyNotes::takeOverOldNotes(bool programNotes)
{
    const QString file = oldNotesFile(m_host->dataDir(id()));
    if (!QFileInfo(file).isFile())
        return;
    if (!programNotes && m_projectFile.isEmpty())
        return;
    QStringList taken = m_host->setting(id(), QStringLiteral("takenOver")).toStringList();
    int count = 0;
    for (const OldNote &o : readOldNotes(file)) {
        if (taken.contains(o.key) || programNotes != (o.note.scope == Scope::Program))
            continue;
        if (!programNotes && o.projectFile != m_projectFile)
            continue;
        if (m_notes.contains(o.key)) {
            taken << o.key;
            continue;
        }
        m_notes.insert(o.key, o.note);
        if (store(o.key)) {
            taken << o.key;
            ++count;
        } else {
            m_notes.remove(o.key);
        }
    }
    if (count == 0)
        return;
    m_host->setSetting(id(), QStringLiteral("takenOver"), taken);
    m_host->showMessage(tr("Sticky Notes: %n note(s) of the add-on Sticky Notes 1.2.1 taken over.", nullptr, count), 8000);
    syncCards();
    resolveAnchors();
    layoutCards();
}

bool StickyNotes::store(const QString &noteId)
{
    const auto it = m_notes.constFind(noteId);
    if (it == m_notes.constEnd())
        return false;
    const Note &n = it.value();
    if (n.scope == Scope::Program) {
        // read again first: another window of the program may have changed its notes
        QJsonObject all = QJsonDocument::fromJson(m_host->setting(id(), QStringLiteral("programNotes")).toString().toUtf8()).object();
        all.insert(n.id, n.toJson());
        m_host->setSetting(id(), QStringLiteral("programNotes"), QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
        return true;
    }
    QString err;
    if (m_host->setProjectData(id(), n.id, QJsonDocument(n.toJson()).toJson(QJsonDocument::Compact), &err))
        return true;
    if (!m_toldStoreError) {
        m_toldStoreError = true;
        m_host->showMessage(tr("A sticky note could not be saved: %1").arg(err), 10000);
    }
    return false;
}

bool StickyNotes::unstore(const Note &note)
{
    if (note.scope == Scope::Program) {
        QJsonObject all = QJsonDocument::fromJson(m_host->setting(id(), QStringLiteral("programNotes")).toString().toUtf8()).object();
        all.remove(note.id);
        m_host->setSetting(id(), QStringLiteral("programNotes"), QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
        return true;
    }
    QString err;
    return m_host->setProjectData(id(), note.id, QByteArray(), &err);
}

void StickyNotes::markDirty(const QString &noteId)
{
    m_dirty.insert(noteId);
    m_saveTimer.start();
}

void StickyNotes::writeDirty()
{
    m_saveTimer.stop();
    const QSet<QString> dirty = m_dirty;
    m_dirty.clear();
    for (const QString &noteId : dirty)
        if (m_notes.contains(noteId))
            store(noteId);
}

void StickyNotes::takeOver()
{
    if (!m_active)
        return;
    takeOverOldNotes(true);
    if (m_host->hasProject())
        takeOverOldNotes(false);
}

void StickyNotes::flush()
{
    recordAnchors(true);
    writeDirty();
}

// ---- the project and the editor

void StickyNotes::onProjectClosing()
{
    // the project is still open: what waits is written into it now
    recordAnchors(true);
    writeDirty();
}

void StickyNotes::onProjectChanged()
{
    cancelPlacing();
    // the notes of the project before were written when it closed (onProjectClosing); the program's are written now
    QSet<QString> rest;
    for (const QString &noteId : std::as_const(m_dirty))
        if (m_notes.value(noteId).scope == Scope::Program)
            rest << noteId;
    m_dirty = rest;
    writeDirty();
    m_anchors.clear();
    m_doc.clear();
    m_textDoc.clear();
    m_openId.clear();
    loadProjectNotes();
    m_projectFile.clear();
    if (m_host->hasProject() && QFileInfo(oldNotesFile(m_host->dataDir(id()))).isFile()) {
        for (const tools::ProjectInfo &p : m_host->openProjects())
            if (p.thisWindow && !p.file.isEmpty())
                m_projectFile = QDir::cleanPath(p.file);
        takeOverOldNotes(false);
    }
    onEditorChanged();
}

void StickyNotes::onProjectDataChanged(const QString &toolId)
{
    if (toolId != id() || !m_active)
        return;
    loadProjectNotes();
    // a note another device moved or changed: its place in the text is looked up again
    m_anchors.clear();
    syncCards();
    resolveAnchors();
    layoutCards();
}

void StickyNotes::onEditorChanged()
{
    if (!m_active)
        return;
    const tools::EditorView v = m_host->editorView();
    QTextDocument *doc = v.text && !v.documentId.isEmpty() ? v.text->document() : nullptr;
    if (v.documentId != m_doc || doc != m_textDoc.data()) {
        // the places of the notes of the document left were kept as the text changed; those that moved are written now
        m_anchorTimer.stop();
        recordAnchors(true);
        m_anchors.clear();
        m_doc = v.documentId;
        m_textDoc = doc;
        // the document's own signal: a change of its text moves the places at once (the program's editorChanged() comes too)
        disconnect(m_textChanges);
        if (doc)
            m_textChanges = connect(doc, &QTextDocument::contentsChanged, this, [this] {
                if (m_anchors.isEmpty())
                    return;
                recordAnchors(false);
                m_anchorTimer.start();
            });
        syncCards();
        resolveAnchors();
    } else if (doc && !m_anchors.isEmpty()) {
        recordAnchors(false); // the places follow the text at once; they are written a moment after the last change
        m_anchorTimer.start();
    }
    if (m_placer) {
        const QRect room = noteRoom(v);
        if (!v.area || !room.isValid())
            cancelPlacing();
        else
            m_placer->setPlace(room, v.paper);
    }
    layoutCards();
}

bool StickyNotes::isShownNow(const Note &note) const
{
    switch (note.scope) {
    case Scope::Program: return true;
    case Scope::Project: return m_host->hasProject();
    case Scope::File:
    case Scope::Text: return !m_doc.isEmpty() && note.document == m_doc;
    }
    return false;
}

void StickyNotes::syncCards()
{
    const tools::EditorView v = m_host->editorView();
    if (v.area)
        m_area = v.area;
    // cards of notes not shown here any more go (what was typed in them is written first)
    for (auto it = m_cards.begin(); it != m_cards.end();) {
        const bool keep = m_area && it.value() && m_notes.contains(it.key()) && isShownNow(m_notes.value(it.key()))
                          && it.value()->parentWidget() == m_area;
        if (keep) {
            ++it;
            continue;
        }
        if (m_dirty.contains(it.key()))
            writeDirty();
        if (Card *card = it.value()) {
            card->hide();
            card->deleteLater();
        }
        it = m_cards.erase(it);
    }
    if (!m_area)
        return;
    for (const Note &n : std::as_const(m_notes)) {
        if (!isShownNow(n))
            continue;
        if (Card *card = m_cards.value(n.id)) {
            if (!card->hasFocusInside())
                card->setNote(n);
            continue;
        }
        auto *card = new Card(m_area, n);
        const QString noteId = n.id;
        m_cards.insert(noteId, card);
        connect(card, &Card::textEdited, this, [this, noteId, card] {
            if (!m_notes.contains(noteId))
                return;
            Note &note = m_notes[noteId];
            note.text = card->text();
            note.modified = QDateTime::currentDateTimeUtc();
            markDirty(noteId);
        });
        connect(card, &Card::colorChosen, this, [this, noteId](int color) {
            if (!m_notes.contains(noteId))
                return;
            Note &note = m_notes[noteId];
            note.color = color;
            note.modified = QDateTime::currentDateTimeUtc();
            m_host->setSetting(id(), QStringLiteral("lastColor"), color);
            markDirty(noteId);
        });
        connect(card, &Card::placementRequested, this, [this, noteId] { choosePlacement(noteId); });
        connect(card, &Card::deleteRequested, this, [this, noteId] { deleteNote(noteId); });
        connect(card, &Card::hoverChanged, this, &StickyNotes::layoutCards);
        connect(card, &Card::openRequested, this, [this, noteId] { cardOpened(noteId); });
        card->hide();
    }
}

void StickyNotes::cardOpened(const QString &noteId)
{
    Card *card = m_cards.value(noteId);
    if (!card)
        return;
    m_openId = noteId;
    card->setOpen(true); // (open first: the text field takes the focus only while it is shown)
    card->focusText();
    layoutCards();
}

void StickyNotes::resolveAnchors()
{
    QTextDocument *doc = m_textDoc.data();
    QString plain;
    bool read = false;
    for (const Note &n : std::as_const(m_notes)) {
        if (n.scope != Scope::Text || n.document != m_doc || m_anchors.contains(n.id))
            continue;
        if (!doc) {
            m_anchors.insert(n.id, QTextCursor());
            continue;
        }
        if (!read) {
            plain = doc->toPlainText();
            read = true;
        }
        const int pos = findAnchor(n, plain);
        QTextCursor c;
        if (pos >= 0) {
            c = QTextCursor(doc);
            c.setPosition(qMin(pos, doc->characterCount() - 1));
        }
        m_anchors.insert(n.id, c);
    }
}

void StickyNotes::recordAnchors(bool save)
{
    QString plain;
    const QTextDocument *read = nullptr;
    for (auto it = m_anchors.cbegin(); it != m_anchors.cend(); ++it) {
        const QTextCursor &c = it.value();
        if (c.isNull() || !m_notes.contains(it.key()) || c.document() != m_textDoc.data())
            continue;
        Note &n = m_notes[it.key()];
        if (n.scope != Scope::Text)
            continue;
        if (read != c.document()) {
            plain = c.document()->toPlainText();
            read = c.document();
        }
        Note moved = n;
        recordAnchor(moved, plain, c.position());
        if (moved.sameContent(n))
            continue;
        n = moved; // (the time of the change stays: only the place moved with the text)
        m_dirty.insert(it.key());
    }
    if (save)
        writeDirty();
}

void StickyNotes::layoutCards()
{
    if (!m_active)
        return;
    const tools::EditorView v = m_host->editorView();
    const QRect room = noteRoom(v);
    const int u = unit();
    if (int(darkTheme()) != m_dark) { // the theme changed: the notes take its light or dark colors
        m_dark = int(darkTheme());
        for (const QPointer<Card> &c : std::as_const(m_cards))
            if (c)
                c->refreshLook();
    }
    const bool can = m_shown && v.area && v.area == m_area && room.width() >= 6 * u && room.height() >= 3 * u;
    const QSize thumb = thumbSize();
    const int leftEdge = room.left() + kEdge, rightEdge = room.right() - kEdge;
    const QRect paper = v.paper;
    auto thumbAt = [&](bool right, int y) {
        int start, end;
        if (right) {
            start = paper.isValid() ? paper.right() + 1 : rightEdge - thumb.width();
            end = rightEdge;
        } else {
            start = leftEdge;
            end = paper.isValid() ? paper.left() : leftEdge + thumb.width();
        }
        // where the page fills the editor, the note reaches over the page's edge
        const int x = qBound(leftEdge, start + (end - start - thumb.width()) / 2, qMax(leftEdge, rightEdge - thumb.width() + 1));
        const int yy = qBound(room.top() + kEdge, y, qMax(room.top() + kEdge, room.bottom() - thumb.height() - kEdge + 1));
        return QRect(QPoint(x, yy), thumb);
    };
    struct Item {
        QString id;
        int y;
        bool visible;
        bool lost;
    };
    QList<Item> items;
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it) {
        if (!it.value() || !m_notes.contains(it.key()))
            continue;
        const Note &n = m_notes[it.key()];
        Item item{it.key(), 0, can, false};
        if (n.scope == Scope::Text) {
            const QTextCursor c = m_anchors.value(it.key());
            if (c.isNull() || !v.text || c.document() != v.text->document()) {
                item.lost = true;
                item.y = room.top() + kEdge;
            } else {
                const QRect cr = v.text->cursorRect(c);
                const int top = v.text->viewport()->mapTo(v.area, cr.topLeft()).y();
                item.y = top;
                item.visible = item.visible && top + cr.height() > room.top() && top < room.bottom();
            }
        } else {
            item.y = room.top() + kEdge + int((room.height() - thumb.height() - 2 * kEdge) * n.height / 100.0);
        }
        items << item;
    }
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.y == b.y ? a.id < b.id : a.y < b.y; });
    QList<QRect> taken[2];
    Card *top = nullptr;
    for (const Item &item : std::as_const(items)) {
        Card *card = m_cards.value(item.id);
        const Note &n = m_notes[item.id];
        const bool focused = card->hasFocusInside();
        const bool dialog = card->property("dialogOpen").toBool();
        if (m_openId == item.id && !focused && !dialog)
            m_openId.clear(); // a tap elsewhere took the focus
        card->setToolTip(item.lost ? tr("The place in the text this note belongs to was not found; the note waits at the top.")
                                   : QString());
        card->setProperty("lost", item.lost);
        if (!(item.visible || (can && (focused || dialog)))) {
            card->hide();
            continue;
        }
        const bool open = focused || dialog || (!m_placer && card->hovered());
        QList<QRect> &side = taken[n.right ? 1 : 0];
        QRect r = thumbAt(n.right, item.y);
        for (int k = 0; k < side.size(); ++k) {
            const auto hit = std::find_if(side.cbegin(), side.cend(), [&](const QRect &used) { return used.intersects(r); });
            if (hit == side.cend())
                break;
            const int next = hit->bottom() + 5;
            r.moveTop(next <= room.bottom() - thumb.height() - kEdge ? next : room.top() + kEdge);
        }
        side << r;
        QRect g = r;
        if (open) {
            // an open note: at most the editor's width less a small edge and 60 % of its height (the size on a tablet)
            const int w = qMin(16 * u, room.width() - 2 * kEdge);
            const int h = qMin(12 * u, qMax(thumb.height(), int(room.height() * 0.6)));
            const int x = n.right ? r.right() + 1 - w : r.left();
            g = QRect(qBound(leftEdge, x, qMax(leftEdge, rightEdge - w + 1)),
                      qBound(room.top() + kEdge, r.top(), qMax(room.top() + kEdge, room.bottom() - h - kEdge + 1)), w, h);
        }
        card->setOpen(open);
        card->setGeometry(g);
        card->show();
        card->raise();
        if (open)
            top = card;
    }
    if (top)
        top->raise();
    if (m_placer)
        m_placer->raise();
}

// ---- deleting, the list

void StickyNotes::deleteNote(const QString &noteId)
{
    QPointer<Card> card = m_cards.value(noteId);
    if (card)
        card->setProperty("dialogOpen", true);
    const bool yes = confirmDelete(card ? card->window() : m_host->window());
    if (card)
        card->setProperty("dialogOpen", false);
    if (yes)
        removeNote(noteId);
    else
        layoutCards();
}

// The question before a note is deleted, unless the writer does not want it any more (item 197; the list window's check box
// "Ask before a note is deleted" brings it back).
bool StickyNotes::confirmDelete(QWidget *parent)
{
    if (!m_host->setting(id(), QStringLiteral("askBeforeDelete"), true).toBool())
        return true;
    // (No is the default: Enter deletes nothing)
    QMessageBox box(QMessageBox::Question, tr("Delete Sticky Note"), tr("Delete this note? This cannot be undone."),
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setObjectName(QStringLiteral("stickyNoteDeleteQuestion"));
    box.setDefaultButton(QMessageBox::No);
    auto *again = new QCheckBox(tr("Do not ask again"), &box);
    again->setObjectName(QStringLiteral("stickyNoteDoNotAsk"));
    box.setCheckBox(again);
    const bool yes = box.exec() == QMessageBox::Yes;
    if (yes && again->isChecked()) {
        m_host->setSetting(id(), QStringLiteral("askBeforeDelete"), false);
        if (m_askBox)
            m_askBox->setChecked(false);
    }
    return yes;
}

// Shows a note: its document in the editor (a note of a place in the text: at its place), a note of the project or the
// program in the editor as it is now, or in the project's first document when none is open (item 196).
void StickyNotes::goTo(const QString &noteId, const QString &firstDocument)
{
    if (!m_notes.contains(noteId))
        return;
    const Note n = m_notes.value(noteId);
    if (!m_shown)
        setShown(true);
    if (n.scope == Scope::File || n.scope == Scope::Text)
        m_host->showDocument(n.document);
    else if (!noteRoom(m_host->editorView()).isValid() && !firstDocument.isEmpty())
        m_host->showDocument(firstDocument);
    if (QWidget *w = m_host->window())
        w->activateWindow();
    // (a card is open while the focus is in it, and the window gets the focus back from the list only in a moment)
    QTimer::singleShot(250, this, [this, noteId] {
        const Card *c = m_cards.value(noteId);
        if (c && c->isVisible() && !c->isOpen() && !QApplication::activeModalWidget())
            cardOpened(noteId);
    });
    // (the editor shows the document in a moment; the note's card is there then)
    QTimer::singleShot(0, this, [this, noteId] {
        if (!m_notes.contains(noteId))
            return;
        onEditorChanged();
        const tools::EditorView v = m_host->editorView();
        if (m_notes.value(noteId).scope == Scope::Text && v.text && v.documentId == m_notes.value(noteId).document) {
            QTextCursor at = m_anchors.value(noteId);
            if (!at.isNull()) {
                at.clearSelection();
                v.text->setTextCursor(at);
                v.text->ensureCursorVisible();
                onEditorChanged();
            }
        }
        cardOpened(noteId);
    });
}

bool StickyNotes::removeNote(const QString &noteId)
{
    if (!m_notes.contains(noteId))
        return false;
    const Note n = m_notes.take(noteId);
    m_dirty.remove(noteId);
    m_anchors.remove(noteId);
    if (m_openId == noteId)
        m_openId.clear();
    unstore(n);
    if (Card *card = m_cards.take(noteId)) {
        card->hide();
        card->deleteLater();
    }
    layoutCards();
    return true;
}

namespace {
// the first text of the binder (the Draft comes first in it), "" when there is none
QString firstText(const QJsonArray &nodes)
{
    for (const QJsonValue &value : nodes) {
        const QJsonObject node = value.toObject();
        if (node.value(QStringLiteral("text")).toBool())
            return node.value(QStringLiteral("id")).toString();
        const QString inside = firstText(node.value(QStringLiteral("children")).toArray());
        if (!inside.isEmpty())
            return inside;
    }
    return QString();
}

void binderPaths(const QJsonArray &nodes, const QString &prefix, QHash<QString, QString> &out)
{
    for (const QJsonValue &value : nodes) {
        const QJsonObject node = value.toObject();
        const QString title = node.value(QStringLiteral("title")).toString();
        const QString path = prefix.isEmpty() ? title : prefix + QStringLiteral(" / ") + title;
        out.insert(node.value(QStringLiteral("id")).toString(), path);
        binderPaths(node.value(QStringLiteral("children")).toArray(), path, out);
    }
}
} // namespace

void StickyNotes::showList()
{
    recordAnchors(true);
    writeDirty();
    QHash<QString, QString> paths;
    QString projectTitle, firstDocument;
    if (m_host->hasProject()) {
        for (const tools::ProjectInfo &p : m_host->openProjects())
            if (p.thisWindow) {
                projectTitle = p.title;
                firstDocument = firstText(p.binder);
                binderPaths(p.binder, QString(), paths);
            }
    }
    QDialog dlg(m_host->window());
    dlg.setObjectName(QStringLiteral("stickyNotesList"));
    dlg.setWindowTitle(tr("Sticky Notes"));
    auto *lay = new QVBoxLayout(&dlg);
    auto *tabs = new QTabWidget(&dlg);
    tabs->setObjectName(QStringLiteral("stickyNotesTabs"));
    lay->addWidget(tabs);
    auto makeList = [&](const QString &objectName) {
        auto *list = new QTreeWidget(tabs);
        list->setObjectName(objectName);
        list->setHeaderLabels({tr("Note"), tr("Where"), QString()});
        list->setRootIsDecorated(false);
        list->setAlternatingRowColors(true);
        list->setUniformRowHeights(true);
        list->header()->setStretchLastSection(false);
        list->header()->setDefaultSectionSize(20 * unit());
        list->header()->setSectionResizeMode(0, QHeaderView::Interactive);
        list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        return list;
    };
    QTreeWidget *program = makeList(QStringLiteral("stickyNotesProgram"));
    QTreeWidget *project = makeList(QStringLiteral("stickyNotesProject"));
    auto tabNames = [this, tabs, program, project] {
        tabs->setTabText(0, tr("Program (%1)").arg(program->topLevelItemCount()));
        tabs->setTabText(1, m_host->hasProject() ? tr("Project (%1)").arg(project->topLevelItemCount()) : tr("Project"));
    };
    QString chosen; // the note to go to when the window closes
    auto go = [&dlg, &chosen](QTreeWidgetItem *item) {
        if (!item || !item->data(0, Qt::UserRole + 2).toBool())
            return;
        chosen = item->data(0, Qt::UserRole).toString();
        dlg.accept();
    };
    auto removeItem = [this, &dlg, tabNames](QTreeWidgetItem *item) {
        if (!item || !confirmDelete(&dlg))
            return;
        if (removeNote(item->data(0, Qt::UserRole).toString())) {
            QTimer::singleShot(0, item->treeWidget(), [item, tabNames] { // (its button was just clicked)
                delete item;
                tabNames();
            });
        }
    };
    QList<Note> notes = m_notes.values();
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.modified > b.modified; });
    for (const Note &n : std::as_const(notes)) {
        QString where = n.right ? tr("right edge") : tr("left edge");
        if (n.scope == Scope::Text)
            where = tr("%1, at “%2”").arg(where, oneLine(n.after.isEmpty() ? n.before : n.after, 30));
        else
            where = tr("%1, %2 % from the top").arg(where).arg(qRound(n.height));
        if (n.scope == Scope::File || n.scope == Scope::Text) {
            const QString path = paths.value(n.document);
            where = (path.isEmpty() ? tr("a document not found") : path) + QStringLiteral(": ") + where;
        } else if (n.scope == Scope::Project) {
            where = tr("the whole project") + QStringLiteral(": ") + where;
        }
        const QString title = n.text.trimmed().isEmpty() ? tr("Empty note") : oneLine(n.text, 80);
        auto *item = new QTreeWidgetItem(n.scope == Scope::Program ? program : project, {title, where});
        QPixmap swatch(12, 12);
        swatch.fill(paperOf(n.color));
        item->setIcon(0, QIcon(swatch));
        item->setToolTip(0, n.text);
        item->setToolTip(1, where);
        item->setData(0, Qt::UserRole, n.id);
        const bool ofDocument = n.scope == Scope::File || n.scope == Scope::Text;
        const bool there = !ofDocument || paths.contains(n.document);
        item->setData(0, Qt::UserRole + 2, there);
        // item 196: per note, Go To and Delete
        auto *cell = new QWidget;
        auto *cl = new QHBoxLayout(cell);
        cl->setContentsMargins(2, 1, 2, 1);
        cl->setSpacing(2);
        auto *goButton = new QToolButton(cell);
        goButton->setObjectName(QStringLiteral("stickyNoteGoTo"));
        goButton->setText(tr("Go To"));
        goButton->setToolTip(!there        ? tr("The note's document is not in the project any more")
                             : ofDocument ? tr("Opens the note's document and shows the note")
                                          : tr("Shows the note in the editor"));
        goButton->setEnabled(there);
        auto *deleteButton = new QToolButton(cell);
        deleteButton->setObjectName(QStringLiteral("stickyNoteListDelete"));
        deleteButton->setText(tr("Delete"));
        deleteButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete")));
        deleteButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        deleteButton->setToolTip(tr("Delete the note"));
        for (QToolButton *b : {goButton, deleteButton}) {
            b->setAccessibleName(QStringLiteral("%1: %2").arg(b->text(), title));
            b->setAutoRaise(false);
            cl->addWidget(b);
        }
        connect(goButton, &QToolButton::clicked, &dlg, [item, go] { go(item); });
        connect(deleteButton, &QToolButton::clicked, &dlg, [item, removeItem] { removeItem(item); });
        QTreeWidget *list = n.scope == Scope::Program ? program : project;
        list->setItemWidget(item, 2, cell);
        item->setSizeHint(2, cell->sizeHint());
    }
    tabs->addTab(program, QString());
    tabs->addTab(project, QString());
    tabNames();
    tabs->setTabToolTip(0, tr("Notes shown in every project"));
    tabs->setTabToolTip(1, projectTitle.isEmpty() ? tr("Open a project to see its notes") : projectTitle);
    if (project->topLevelItemCount() > 0 || program->topLevelItemCount() == 0)
        tabs->setCurrentIndex(1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    for (QTreeWidget *list : {program, project}) {
        connect(list, &QTreeWidget::itemActivated, &dlg, [go](QTreeWidgetItem *item, int) { go(item); }); // (Enter, a double click)
        auto *del = new QAction(list);
        del->setShortcut(QKeySequence(Qt::Key_Delete));
        del->setShortcutContext(Qt::WidgetShortcut);
        list->addAction(del);
        connect(del, &QAction::triggered, &dlg, [list, removeItem] { removeItem(list->currentItem()); });
    }
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto *ask = new QCheckBox(tr("Ask before a note is deleted"), &dlg);
    ask->setObjectName(QStringLiteral("stickyNotesAsk"));
    ask->setChecked(m_host->setting(id(), QStringLiteral("askBeforeDelete"), true).toBool());
    connect(ask, &QCheckBox::toggled, &dlg, [this](bool on) { m_host->setSetting(id(), QStringLiteral("askBeforeDelete"), on); });
    m_askBox = ask;
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(ask);
    bottom->addStretch(1);
    bottom->addWidget(buttons);
    lay->addLayout(bottom);
    // (the width of the first column: a state kept by a version with two columns is not used)
    for (const auto &[list, key] : {std::pair<QTreeWidget *, QString>{program, QStringLiteral("list/programNoteWidth")},
                                    {project, QStringLiteral("list/projectNoteWidth")}})
        if (const int w = m_host->setting(id(), key).toInt(); w >= 4 * unit() && w <= 80 * unit())
            list->setColumnWidth(0, w);
    const QSize want(48 * unit(), 22 * unit());
    if (QWidget *w = m_host->window())
        dlg.resize(want.boundedTo(w->size() * 0.9));
    else
        dlg.resize(want);
    dlg.exec();
    m_host->setSetting(id(), QStringLiteral("list/programNoteWidth"), program->columnWidth(0));
    m_host->setSetting(id(), QStringLiteral("list/projectNoteWidth"), project->columnWidth(0));
    if (!chosen.isEmpty())
        goTo(chosen, firstDocument);
}

// ---- for the suite

QString StickyNotes::notesJson() const
{
    QJsonObject o;
    for (const Note &n : std::as_const(m_notes))
        o.insert(n.id, n.toJson());
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

QStringList StickyNotes::shownIds() const
{
    QStringList out;
    for (auto it = m_cards.cbegin(); it != m_cards.cend(); ++it)
        if (it.value() && it.value()->isVisible())
            out << it.key();
    out.sort();
    return out;
}

QString StickyNotes::placeNote(int areaX, int areaY, const QString &scopeName)
{
    bool known = false;
    const Scope s = scopeFromKey(scopeName, &known);
    if (!m_active || !known)
        return QString();
    return createAt(QPoint(areaX, areaY), int(s));
}

bool StickyNotes::setNoteText(const QString &noteId, const QString &text)
{
    if (!m_notes.contains(noteId))
        return false;
    if (Card *card = m_cards.value(noteId)) {
        card->editor()->setPlainText(text); // as typed: textEdited
        return true;
    }
    Note &n = m_notes[noteId];
    n.text = text;
    n.modified = QDateTime::currentDateTimeUtc();
    markDirty(noteId);
    return true;
}

} // namespace stickynotes
} // namespace qb
