#include "ui/RevisionWindow.h"

#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/PageBook.h"
#include "compile/Progress.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/RevisionList.h"
#include "ui/Theme.h"
#ifdef Q_OS_ANDROID
#include "android/Mobile.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <limits>
#endif

#include <QButtonGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace qb {

using revision::Kind;
using revision::Mark;
using revision::Marks;
using Source = RevisionPages::Source;

namespace {

const QString kPlace = QStringLiteral("revisionPlace");
const QString kFormat = QStringLiteral("revisionFormat");
const QString kGeometry = QStringLiteral("revisionGeometry");
const QString kListShown = QStringLiteral("revisionListShown");

QIcon kindIcon(Kind k, int size = 16)
{
    QPixmap pm(size * 2, size * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(revision::kindColor(k));
    p.drawRoundedRect(QRectF(1, 2, size - 2, size - 5), 2, 2);
    p.setPen(QPen(revision::kindLine(k), 2));
    p.drawLine(QPointF(1, size - 2), QPointF(size - 1, size - 2));
    if (k == Kind::Cut)
        p.drawLine(QPointF(2, size / 2.0 - 0.5), QPointF(size - 2, size / 2.0 - 0.5));
    return QIcon(pm);
}

QToolButton *tool(QWidget *parent, const QString &name, const QIcon &icon, const QString &tip)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(name);
    b->setIcon(icon);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setAutoRaise(true);
    b->setIconSize(QSize(20, 20));
    b->setMinimumSize(32, 32); // (large enough for a finger)
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

QToolButton *kindButton(QWidget *parent, Kind k, const QString &prefix)
{
    auto *b = tool(parent, prefix + revision::kindKey(k), kindIcon(k), QString());
    b->setText(revision::kindName(k));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setCheckable(true);
    b->setAccessibleName(revision::kindName(k));
    return b;
}

} // namespace

// ---------------------------------------------------------------- what belongs to a mark

RevisionBubble::RevisionBubble(QWidget *parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("revisionBubble"));
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setAttribute(Qt::WA_AcceptTouchEvents); // (a touch beside its buttons does not reach the page below)
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(8, 8, 8, 8);
    l->setSpacing(6);
    auto *kinds = new QHBoxLayout;
    kinds->setSpacing(2);
    m_kinds = new QButtonGroup(this);
    for (Kind k : revision::allKinds()) {
        QToolButton *b = kindButton(this, k, QStringLiteral("bubbleKind_"));
        m_kinds->addButton(b, int(k));
        kinds->addWidget(b);
    }
    kinds->addStretch(1);
    l->addLayout(kinds);
    connect(m_kinds, &QButtonGroup::idClicked, this, [this](int k) {
        if (m_marks && !m_filling)
            m_marks->change(m_id, [k](Mark &m) { m.kind = Kind(k); }, tr("Kind of the Mark"));
    });
    m_passage = new QLabel(this);
    m_passage->setObjectName(QStringLiteral("bubblePassage"));
    m_passage->setWordWrap(true);
    m_passage->setTextFormat(Qt::PlainText);
    l->addWidget(m_passage);
    m_note = new QPlainTextEdit(this);
    m_note->setObjectName(QStringLiteral("bubbleNote"));
    m_note->setPlaceholderText(tr("Note: what is to be done here?"));
    m_note->setAccessibleName(tr("Note"));
    m_note->setTabChangesFocus(true);
    m_note->setFixedHeight(66);
    m_note->installEventFilter(this);
    m_noteTimer.setSingleShot(true);
    m_noteTimer.setInterval(1200);
    connect(&m_noteTimer, &QTimer::timeout, this, &RevisionBubble::commit);
    connect(m_note, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_filling && m_note->hasFocus())
            m_noteTimer.start();
    });
    l->addWidget(m_note);
    m_ink = new InkNote(this);
    m_ink->setFixedHeight(120);
    l->addWidget(m_ink);
    auto *row = new QHBoxLayout;
    row->setSpacing(4);
    m_byHand = tool(this, QStringLiteral("bubbleByHand"), icons::action(QStringLiteral("document-edit")), tr("Write a note by hand"));
    m_byHand->setText(tr("By Hand"));
    m_byHand->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_byHand->setCheckable(true);
    m_clearInk = tool(this, QStringLiteral("bubbleInkBack"), icons::action(QStringLiteral("edit-undo")), tr("Take the last stroke back"));
    QToolButton *toText = tool(this, QStringLiteral("bubbleToText"), icons::action(QStringLiteral("go-jump")), tr("Show this passage in the editor"));
    toText->setText(tr("Go to Text"));
    toText->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    QToolButton *del = tool(this, QStringLiteral("bubbleDelete"), icons::action(QStringLiteral("edit-delete")), tr("Delete this mark (the text stays as it is)"));
    m_done = new QPushButton(this);
    m_done->setObjectName(QStringLiteral("bubbleDone"));
    m_done->setAutoDefault(false);
    auto *ok = new QPushButton(tr("Close"), this);
    ok->setObjectName(QStringLiteral("bubbleClose"));
    ok->setAutoDefault(false);
    for (QWidget *w : std::initializer_list<QWidget *>{m_byHand, m_clearInk, toText, del})
        row->addWidget(w);
    row->addStretch(1);
    row->addWidget(m_done);
    row->addWidget(ok);
    l->addLayout(row);
    connect(m_byHand, &QToolButton::toggled, this, [this](bool on) {
        if (m_filling)
            return;
        m_ink->setVisible(on);
        m_clearInk->setVisible(on);
#ifdef Q_OS_ANDROID
        if (on && m_note->hasFocus()) // (who writes by hand needs the room of the keyboard)
            parentWidget()->setFocus();
#endif
        adjustSize();
        emit sizeChanged();
    });
    connect(m_clearInk, &QToolButton::clicked, m_ink, &InkNote::undoStroke);
    connect(m_ink, &InkNote::changed, this, [this] {
        if (!m_marks || m_filling)
            return;
        const QJsonObject ink = m_ink->ink();
        m_marks->change(m_id, [&ink](Mark &m) { m.ink = ink; }, tr("Note by Hand"));
        m_clearInk->setEnabled(!m_ink->isEmpty());
    });
    connect(toText, &QToolButton::clicked, this, [this] {
        commit();
        emit this->toText(m_id);
    });
    connect(del, &QToolButton::clicked, this, [this] {
        if (!m_marks)
            return;
        const QString id = m_id;
        m_id.clear();
        hide();
        m_marks->remove({id});
        emit closed();
    });
    connect(m_done, &QPushButton::clicked, this, [this] {
        commit();
        if (const Mark *m = m_marks ? m_marks->mark(m_id) : nullptr) {
            const bool now = !m->done;
            m_marks->setDone(m_id, now);
            if (now)
                done();
        }
    });
    connect(ok, &QPushButton::clicked, this, &RevisionBubble::done);
#ifdef Q_OS_ANDROID
    // (the field keeps the keyboard until the finger is up: as the keyboard closes, the bubble goes back to its place, away from under the finger.
    // The proxy: else a press on a button without focus gives it to the pages behind)
    m_done->setFocusPolicy(Qt::NoFocus);
    ok->setFocusPolicy(Qt::NoFocus);
    setFocusProxy(m_note);
#endif
    hide();
}

void RevisionBubble::open(Marks *marks, const QString &id)
{
    if (!m_id.isEmpty() && m_id != id)
        commit();
    m_marks = marks;
    m_id = id;
    m_filling = true;
    const Mark *m = marks->mark(id);
    m_note->setPlainText(m ? m->note : QString());
    m_ink->setInk(m ? m->ink : QJsonObject());
    const bool hand = m && !m->ink.isEmpty();
    m_byHand->setChecked(hand);
    m_ink->setVisible(hand);
    m_clearInk->setVisible(hand);
    m_filling = false;
    refresh();
    show();
    raise();
}

void RevisionBubble::refresh()
{
    const Mark *m = m_marks ? m_marks->mark(m_id) : nullptr;
    if (!m) {
        if (!m_id.isEmpty()) {
            m_id.clear();
            hide();
            emit closed();
        }
        return;
    }
    m_filling = true;
    m_kinds->button(int(m->kind))->setChecked(true);
    const bool can = m_marks->whyNot().isEmpty();
    for (QAbstractButton *b : m_kinds->buttons())
        b->setEnabled(can);
    m_note->setReadOnly(!can);
    m_ink->setReadOnly(!can);
    if (!m_note->hasFocus() && m_note->toPlainText() != m->note)
        m_note->setPlainText(m->note);
    if (m_ink->ink() != m->ink)
        m_ink->setInk(m->ink);
    m_clearInk->setEnabled(can && !m->ink.isEmpty());
    for (const char *name : {"bubbleDelete", "bubbleByHand"})
        findChild<QWidget *>(QLatin1String(name))->setEnabled(can);
    m_done->setEnabled(can);
    m_done->setText(m->done ? tr("Open Again") : tr("Done"));
    QString line;
    if (m->gone)
        line = tr("These words are not in the text any more.");
    else if (m->rewritten())
        line = tr("Rewritten since it was marked.");
    if (!m->gone && !m_onPages)
        line = tr("This passage is not on the pages as they are shown now.");
    m_passage->setText(line);
    m_passage->setVisible(!line.isEmpty());
    m_filling = false;
    adjustSize();
}

void RevisionBubble::setOnPages(bool on)
{
    if (m_onPages == on)
        return;
    m_onPages = on;
    refresh();
}

void RevisionBubble::commit()
{
    m_noteTimer.stop();
    const Mark *m = m_marks ? m_marks->mark(m_id) : nullptr;
    const QString t = m_note->toPlainText().trimmed();
    if (m && m->note != t && m_marks->whyNot().isEmpty())
        m_marks->change(m_id, [t](Mark &x) { x.note = t; }, tr("Note"));
}

void RevisionBubble::done()
{
    commit();
    m_id.clear();
    hide();
    emit closed();
}

void RevisionBubble::focusNote() { m_note->setFocus(); }

void RevisionBubble::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        done();
        return;
    }
    QFrame::keyPressEvent(e);
}

bool RevisionBubble::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_note && e->type() == QEvent::FocusOut)
        commit();
    if (o == m_note && e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Escape || ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier))) {
            done();
            return true;
        }
    }
    return QFrame::eventFilter(o, e);
}

// ---------------------------------------------------------------- the window

RevisionWindow::RevisionWindow(Project *project) : QWidget(nullptr, Qt::Window), m_project(project), m_marks(project->revisionMarks())
{
    setObjectName(QStringLiteral("revisionWindow"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Revision Pass - %1").arg(project->title()));
    setWindowIcon(icons::action(QStringLiteral("qb-revision")));
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    m_pages = new RevisionPages(this);
    m_list = new RevisionList(this);
    m_list->setCompact(true);
    buildBar();
    l->addWidget(m_bar);
    m_stale = new QFrame(this);
    m_stale->setObjectName(QStringLiteral("revisionStale"));
    m_stale->setFrameShape(QFrame::StyledPanel);
    auto *sl = new QHBoxLayout(m_stale);
    sl->setContentsMargins(8, 4, 8, 4);
    m_staleText = new QLabel(tr("The text has changed since these pages were made."), m_stale);
    m_staleText->setWordWrap(true);
    sl->addWidget(m_staleText, 1);
    auto *again = new QPushButton(tr("Make the Pages Again"), m_stale);
    again->setObjectName(QStringLiteral("revisionAgain"));
    again->setFocusPolicy(Qt::NoFocus);
    connect(again, &QPushButton::clicked, this, &RevisionWindow::makePages);
    sl->addWidget(again);
    m_stale->hide();
    l->addWidget(m_stale);
    m_split = new QSplitter(Qt::Horizontal, this);
    m_split->addWidget(m_pages);
    m_split->addWidget(m_list);
    m_split->setStretchFactor(0, 1);
    m_split->setStretchFactor(1, 0);
    m_split->setCollapsible(0, false);
    m_split->setCollapsible(1, false);
    m_list->setMinimumWidth(210);
    m_split->setSizes({900, 290});
    l->addWidget(m_split, 1);
    m_message = new QLabel(m_pages);
    m_message->setObjectName(QStringLiteral("revisionMessage"));
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setAutoFillBackground(true);
    m_message->setFrameShape(QFrame::StyledPanel);
    m_message->setMargin(10);
    m_message->hide();
    m_progress = new QProgressBar(m_pages);
    m_progress->setObjectName(QStringLiteral("revisionProgress"));
    m_progress->setRange(0, 0);
    m_progress->setFormat(tr("Making the pages..."));
    m_progress->hide();
    m_bubble = new RevisionBubble(m_pages);
    m_sayTimer.setSingleShot(true);
    connect(&m_sayTimer, &QTimer::timeout, m_message, &QWidget::hide);

    m_pages->setMarks(m_marks);
    m_list->setPageOf([this](const QString &id) {
        const int p = m_pages->pageOfMark(id);
        return p < 0 || !m_pages->book() ? QString() : m_pages->book()->pageLabel(p);
    });
    m_list->setMarks(project, m_marks);
    connect(m_pages, &RevisionPages::pageChanged, this, [this] {
        updateBar();
        placeBubble();
        rememberPlace();
    });
    connect(m_pages, &RevisionPages::zoomChanged, this, [this] {
        updateBar();
        placeBubble();
    });
    connect(m_pages->verticalScrollBar(), &QScrollBar::valueChanged, this, &RevisionWindow::placeBubble);
    connect(m_pages->horizontalScrollBar(), &QScrollBar::valueChanged, this, &RevisionWindow::placeBubble);
    connect(m_pages, &RevisionPages::marked, this, &RevisionWindow::mark);
    connect(m_pages, &RevisionPages::markOpened, this, [this](const QString &id, Source source) { openBubble(id, source == Source::Mouse); });
    connect(m_pages, &RevisionPages::nothingHit, this, [this] {
        m_bubble->done();
        m_pages->setFocus();
    });
    connect(m_pages, &RevisionPages::erased, this, [this](const QStringList &ids) {
        if (const QString why = m_marks->whyNot(); !why.isEmpty()) {
            say(tr("No mark can be changed here: %1.").arg(why));
            return;
        }
        m_marks->remove(ids);
        say(tr("%n mark(s) removed", nullptr, int(ids.size())));
    });
    connect(m_bubble, &RevisionBubble::closed, this, [this] {
        m_pages->select(QString());
        m_list->setCurrent(QString());
        m_pages->setFocus();
    });
    connect(m_bubble, &RevisionBubble::sizeChanged, this, &RevisionWindow::placeBubble);
#ifdef Q_OS_ANDROID
    // (Android) the bubble stands above the on-screen keyboard as a whole, with its buttons, as long as that is open
    m_keysTimer.setSingleShot(true);
    connect(&m_keysTimer, &QTimer::timeout, this, [this] {
        if (QGuiApplication::mouseButtons() != Qt::NoButton) { // (first the tap, then the move)
            m_keysTimer.start(150);
            return;
        }
        const QPoint was = m_bubble->pos();
        placeBubble();
        // (Android moved the window up for the field where it was before: it measures again)
        if (m_bubble->isVisible() && m_bubble->pos() != was && m_bubble->isAncestorOf(focusWidget()) && QGuiApplication::inputMethod()->isVisible())
            QGuiApplication::inputMethod()->show();
    });
    const auto keys = [this] { m_keysTimer.start(60); };
    connect(QGuiApplication::inputMethod(), &QInputMethod::visibleChanged, this, keys);
    connect(QGuiApplication::inputMethod(), &QInputMethod::keyboardRectangleChanged, this, keys);
#endif
    connect(m_bubble, &RevisionBubble::toText, this, &RevisionWindow::toText);
    connect(m_list, &RevisionList::goTo, this, &RevisionWindow::showMark);
    connect(m_list, &RevisionList::toText, this, &RevisionWindow::toText);
    connect(m_list, &RevisionList::showDoneChanged, m_pages, &RevisionPages::setShowDone);
    m_pages->setShowDone(m_list->showDone());
    connect(m_marks, &Marks::changed, this, [this] {
        m_bubble->refresh();
        updateBar();
        placeBubble();
    });
    connect(m_marks, &Marks::failed, this, [this](const QString &why) { say(tr("A mark could not be written; it is tried again. (%1)").arg(why)); });

    // the text changes behind the window
    const auto stale = [this] {
        if (!m_making) {
            m_changed = true;
            m_staleTimer.start();
        }
    };
    m_staleTimer.setSingleShot(true);
    m_staleTimer.setInterval(600);
    connect(&m_staleTimer, &QTimer::timeout, this, &RevisionWindow::updateStale);
    DocumentStore *docs = project->docs();
    connect(docs, &DocumentStore::textEdited, this, stale);
    connect(docs, &DocumentStore::contentSet, this, stale);
    connect(docs, &DocumentStore::reloaded, this, [stale](const QString &, bool notes) {
        if (!notes)
            stale();
    });
    connect(project->model(), &QAbstractItemModel::rowsMoved, this, stale);
    connect(project->model(), &QAbstractItemModel::rowsInserted, this, stale);
    connect(project->model(), &QAbstractItemModel::rowsRemoved, this, stale);
    connect(project->model(), &QAbstractItemModel::modelReset, this, stale);
    connect(project, &Project::stylesChanged, this, stale);

    auto key = [this](const QKeySequence &k, auto what) {
        auto *s = new QShortcut(k, this);
        connect(s, &QShortcut::activated, this, what);
    };
    key(QKeySequence::Undo, [this] { m_undo->click(); });
    key(QKeySequence::Redo, [this] { m_redo->click(); });
    key(QKeySequence(Qt::CTRL | Qt::Key_0), [this] { m_pages->setZoom(0); });
    key(QKeySequence::ZoomIn, [this] { m_pages->zoomStep(true); });
    key(QKeySequence::ZoomOut, [this] { m_pages->zoomStep(false); });
    key(QKeySequence(Qt::Key_F5), [this] { makePages(); });
    key(QKeySequence(Qt::Key_F11), [this] { isFullScreen() ? showNormal() : showFullScreen(); });
    key(QKeySequence::Close, [this] { close(); });

    const QByteArray g = QByteArray::fromBase64(project->uiState.value(kGeometry).toByteArray());
    if (g.isEmpty() || !restoreGeometry(g)) {
        const QRect room = screen() ? screen()->availableGeometry() : QRect(0, 0, 1280, 800);
        resize(qMin(1240, room.width() * 9 / 10), qMin(900, room.height() * 9 / 10));
    }
    // (on a narrow screen the pages need the room)
    const QVariant listShown = project->uiState.value(kListShown);
    m_list->setVisible(listShown.isValid() ? listShown.toBool() : width() >= 900);
    m_listButton->setChecked(!m_list->isHidden());
    updateBar();
}

RevisionWindow::~RevisionWindow() = default;

void RevisionWindow::buildBar()
{
    m_bar = new QWidget(this);
    m_bar->setObjectName(QStringLiteral("revisionBar"));
    auto *rows = new QVBoxLayout(m_bar);
    rows->setContentsMargins(6, 4, 6, 4);
    rows->setSpacing(2);
    auto *top = new QHBoxLayout, *below = new QHBoxLayout;
    m_below = below;
    top->setSpacing(4);
    below->setSpacing(2);
    rows->addLayout(top);
    rows->addLayout(below);

    m_prev = tool(m_bar, QStringLiteral("revisionPagePrev"), icons::action(QStringLiteral("go-previous")), tr("To the page before"));
    m_next = tool(m_bar, QStringLiteral("revisionPageNext"), icons::action(QStringLiteral("go-next")), tr("To the next page"));
    connect(m_prev, &QToolButton::clicked, m_pages, [this] { m_pages->turn(-1); });
    connect(m_next, &QToolButton::clicked, m_pages, [this] { m_pages->turn(1); });
    m_pageField = new QLineEdit(m_bar);
    m_pageField->setObjectName(QStringLiteral("revisionPageField"));
    m_pageField->setAlignment(Qt::AlignHCenter);
    m_pageField->setFixedWidth(fontMetrics().horizontalAdvance(QStringLiteral("00000")) + 16);
    m_pageField->setToolTip(tr("Page; type a number to go there"));
    m_pageField->setAccessibleName(tr("Page"));
    connect(m_pageField, &QLineEdit::returnPressed, this, [this] {
        const auto *b = m_pages->book();
        if (!b)
            return;
        // the number that the book prints on the page, else the count of the pages from the first
        const QString want = m_pageField->text().trimmed();
        int to = -1;
        for (int i = 0; i < b->pageCount() && to < 0; ++i)
            if (b->pageLabel(i).compare(want, Qt::CaseInsensitive) == 0)
                to = i;
        bool number = false;
        const int n = want.toInt(&number);
        if (to < 0 && number)
            to = qBound(1, n, b->pageCount()) - 1;
        if (to >= 0)
            m_pages->setPage(to);
        updateBar();
        m_pages->setFocus();
    });
    m_pageCount = new QLabel(m_bar);
    m_pageCount->setObjectName(QStringLiteral("revisionPageCount"));
    m_chapters = new QComboBox(m_bar);
    m_chapters->setObjectName(QStringLiteral("revisionChapters"));
    m_chapters->setToolTip(tr("To a chapter"));
    m_chapters->setAccessibleName(tr("Chapters"));
    m_chapters->setMinimumContentsLength(6); // (they get wider with the window; held upright, a tablet with larger letters needs the room)
    m_chapters->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(m_chapters, &QComboBox::activated, this, [this](int i) {
        m_pages->setPage(m_chapters->itemData(i).toInt());
        m_pages->setFocus();
    });
    m_look = new QComboBox(m_bar);
    m_look->setObjectName(QStringLiteral("revisionLook"));
    m_look->setToolTip(tr("The look of the pages: the formats of File > Compile. Only these pages change, not what you compile."));
    m_look->setAccessibleName(tr("Look of the pages"));
    m_look->setMinimumContentsLength(6);
    m_look->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const compile::Format &f : compile::allFormats())
        m_look->addItem(compile::shownName(f), f.name);
    m_look->setCurrentIndex(qMax(0, m_look->findData(formatName())));
    connect(m_look, &QComboBox::activated, this, [this](int i) {
        if (!m_project)
            return;
        m_project->uiState[kFormat] = m_look->itemData(i).toString();
        m_project->markUiStateDirty();
        makePages();
        m_pages->setFocus();
    });
    m_smaller = tool(m_bar, QStringLiteral("revisionSmaller"), icons::action(QStringLiteral("zoom-out")), tr("Smaller"));
    m_whole = tool(m_bar, QStringLiteral("revisionWhole"), icons::action(QStringLiteral("zoom-fit-best")), tr("The whole page"));
    m_larger = tool(m_bar, QStringLiteral("revisionLarger"), icons::action(QStringLiteral("zoom-in")), tr("Larger"));
    connect(m_smaller, &QToolButton::clicked, m_pages, [this] { m_pages->zoomStep(false); });
    connect(m_larger, &QToolButton::clicked, m_pages, [this] { m_pages->zoomStep(true); });
    connect(m_whole, &QToolButton::clicked, m_pages, [this] { m_pages->setZoom(0); });
    m_listButton = tool(m_bar, QStringLiteral("revisionListButton"), icons::action(QStringLiteral("qb-revision-list")), tr("Show or hide the to-do list"));
    m_listButton->setText(tr("To-Do List"));
    m_listButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_listButton->setCheckable(true);
    connect(m_listButton, &QToolButton::clicked, this, [this](bool on) {
        m_list->setVisible(on);
        if (m_project) {
            m_project->uiState[kListShown] = on;
            m_project->markUiStateDirty();
        }
    });
    top->addWidget(m_prev);
    top->addWidget(m_pageField);
    top->addWidget(m_pageCount);
    top->addWidget(m_next);
    top->addSpacing(6);
    top->addWidget(m_chapters, 2);
    top->addWidget(m_look, 1);
    top->addSpacing(6);
    top->addWidget(m_smaller);
    top->addWidget(m_whole);
    top->addWidget(m_larger);

    m_kinds = new QButtonGroup(this);
    for (Kind k : revision::allKinds()) {
        QToolButton *b = kindButton(m_bar, k, QStringLiteral("revisionKind_"));
        m_kinds->addButton(b, int(k));
        b->setToolTip(tr("New marks are of the kind \"%1\" (key %2)").arg(revision::kindName(k)).arg(int(k) + 1));
        below->addWidget(b);
    }
    m_kinds->button(int(m_kind))->setChecked(true);
    connect(m_kinds, &QButtonGroup::idClicked, this, [this](int k) { chooseKind(Kind(k)); });
    below->addSpacing(8);
    m_finger = tool(m_bar, QStringLiteral("revisionFinger"), icons::action(QStringLiteral("draw-highlight")), tr("Mark with a finger. Off: a finger turns the pages. Two fingers turn and zoom in both cases."));
    m_finger->setText(tr("Finger Marks"));
    m_finger->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_finger->setCheckable(true);
    connect(m_finger, &QToolButton::toggled, m_pages, &RevisionPages::setFingerMarks);
    below->addWidget(m_finger);
    below->addStretch(1);
    m_undo = tool(m_bar, QStringLiteral("revisionUndo"), icons::action(QStringLiteral("edit-undo")), QString());
    m_redo = tool(m_bar, QStringLiteral("revisionRedo"), icons::action(QStringLiteral("edit-redo")), QString());
    connect(m_undo, &QToolButton::clicked, this, [this] {
        m_bubble->commit();
        if (m_marks)
            m_marks->undo();
    });
    connect(m_redo, &QToolButton::clicked, this, [this] {
        if (m_marks)
            m_marks->redo();
    });
#ifdef Q_OS_ANDROID
    // (the letters of a tablet are wider: held upright, the lower row has no room for these two in German. And a window of a tablet has no title bar)
    auto *close = new QPushButton(tr("Close"), m_bar);
    close->setObjectName(QStringLiteral("revisionClose"));
    close->setAutoDefault(false);
    close->setFocusPolicy(Qt::NoFocus);
    close->setMinimumHeight(32);
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    top->addSpacing(6);
    top->addWidget(m_undo);
    top->addWidget(m_redo);
    top->addSpacing(6);
    top->addWidget(close);
#else
    below->addWidget(m_undo);
    below->addWidget(m_redo);
#endif
    below->addWidget(m_listButton);
}

// 0.116.0: the lower row has the words of its buttons as long as they fit. In a narrow window the to-do list's button goes without its word first, then
// the finger's, then the kinds: the pictures and the tips stay, and no word is ever cut off. What it needs depends on the letters, so it is measured.
void RevisionWindow::fitBar()
{
    const auto words = [this](int without) {
        const auto set = [](QAbstractButton *b, bool on) { static_cast<QToolButton *>(b)->setToolButtonStyle(on ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly); };
        set(m_listButton, without < 1);
        set(m_finger, without < 2);
        for (QAbstractButton *b : m_kinds->buttons())
            set(b, without < 3);
    };
    if (m_rowNeeds.isEmpty()) {
        const QMargins around = m_bar->layout()->contentsMargins();
        for (int without = 0; without < 3; ++without) {
            words(without);
            m_below->invalidate();
            m_rowNeeds << m_below->sizeHint().width() + around.left() + around.right();
        }
    }
    int without = 0;
    while (without < m_rowNeeds.size() && m_rowNeeds.at(without) > width())
        ++without;
    words(without);
}

QString RevisionWindow::formatName() const
{
    if (!m_project)
        return {};
    const QString own = m_project->uiState.value(kFormat).toString();
    for (const compile::Format &f : compile::allFormats())
        if (f.name == own)
            return own;
    return m_project->compile.formatName;
}

void RevisionWindow::startAt(const QString &document, int position, bool always)
{
    m_startDocument = document;
    m_startPosition = position;
    m_startAlways = always;
}

bool RevisionWindow::makePages()
{
    if (m_making || !m_project)
        return false;
    m_making = true;
    m_bubble->commit();
    m_staleTimer.stop();
    m_stale->hide();
    m_bar->setEnabled(false);
    m_progress->setRange(0, 0);
    m_progress->setGeometry(m_pages->width() / 2 - 150, m_pages->height() / 2 - 14, 300, 28);
    m_progress->show();
    m_progress->raise();
    QPointer<RevisionWindow> self(this);
    QElapsedTimer took;
    took.start();
    QString error;
    std::shared_ptr<compile::PageBook> book;
    {
        DocumentStore::Hold hold; // (every text is read one after the other)
        compile::progress::Scope scope([self](double share) {
            if (!self)
                return;
            if (share >= 0) {
                self->m_progress->setRange(0, 1000);
                self->m_progress->setValue(int(share * 1000));
            }
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        });
        compile::Compiler compiler(m_project, compile::formatByName(formatName()), m_project->compile, {AppSettings::instance().forename, AppSettings::instance().surname});
        compile::ReadingSource source;
        compiler.setReading(&source);
        const compile::Manuscript m = compiler.build();
        bool anything = false;
        for (const compile::Paragraph &p : m.paragraphs)
            anything = anything || !p.sourceId.isEmpty();
        if (!self || !m_project)
            return false;
        if (anything)
            book = compile::PageBook::make(m, source, &error);
        else
            error = tr("There is nothing to read yet: no document of the Draft has a text that is compiled.");
    }
    if (!self || !m_project)
        return false;
    m_lastTook = took.elapsed();
    m_progress->hide();
    m_bar->setEnabled(true);
    m_making = false;
    m_changed = false;
    const bool first = !m_made;
    if (!book)
        m_made = false;
    m_lastPen.clear();
    m_filling = true;
    m_chapters->clear();
    if (book)
        for (const auto &c : book->chapters())
            m_chapters->addItem(QString(qMax(0, c.level - 1) * 3, QLatin1Char(' ')) + c.title.simplified(), c.page);
    m_chapters->setEnabled(m_chapters->count() > 0);
    m_filling = false;
    m_pages->setBook(book);
    if (!book) {
        m_sayTimer.stop();
        m_message->setText(error);
        m_message->show();
        m_message->setGeometry(m_pages->width() / 2 - 190, m_pages->height() / 2 - 50, 380, 100);
    } else {
        m_message->hide();
        if (first)
            restorePlace(); // (before the page shown first is remembered as the place)
        m_made = true;
        rememberPlace();
    }
    m_list->refresh(); // (the pages of the items)
    if (!m_bubble->id().isEmpty())
        m_bubble->setOnPages(m_pages->pageOfMark(m_bubble->id()) >= 0);
    updateBar();
    placeBubble();
    return book != nullptr;
}

void RevisionWindow::rememberPlace()
{
    const auto *b = m_pages->book();
    if (!b || !m_project || m_making || !m_made)
        return;
    const QList<int> shown = m_pages->shownPages();
    for (int p : shown)
        for (const auto &line : b->lines(p)) {
            const auto spots = b->spots(line.from, line.to);
            if (spots.isEmpty())
                continue;
            const QString at = spots.first().document + QLatin1Char('|') + QString::number(spots.first().title ? -1 : spots.first().start);
            if (m_project->uiState.value(kPlace).toString() != at) {
                m_project->uiState[kPlace] = at;
                m_project->markUiStateDirty();
            }
            return;
        }
}

void RevisionWindow::restorePlace()
{
    const auto *b = m_pages->book();
    if (!b || !m_project)
        return;
    const QString kept = m_project->uiState.value(kPlace).toString();
    QString document = kept.section(QLatin1Char('|'), 0, 0);
    int at = kept.section(QLatin1Char('|'), 1, 1).toInt();
    if (document.isEmpty() || m_startAlways) {
        document = m_startDocument;
        at = m_startPosition;
    }
    if (document.isEmpty())
        return;
    auto go = [&](const compile::PageBook::Spot &s) {
        const auto places = b->places(s);
        if (places.isEmpty() || b->pageOf(places.first().first) < 0)
            return false;
        m_pages->showPlace(places.first().first);
        return true;
    };
    const int size = int(b->sourceText(document).size());
    at = qMin(at, qMax(0, size - 1));
    if (at < 0 ? go({document, true, 0, 0}) : (go({document, false, at, qMin(size, at + 200)}) || go({document, false, 0, size})))
        return;
    go({document, true, 0, 0});
}

// ---------------------------------------------------------------- marking

void RevisionWindow::chooseKind(Kind k)
{
    m_kind = k;
    m_kinds->button(int(k))->setChecked(true);
    m_pages->setKind(k);
}

void RevisionWindow::mark(int from, int to, Source source)
{
    const auto *b = m_pages->book();
    if (!b || !m_marks)
        return;
    if (const QString why = m_marks->whyNot(); !why.isEmpty()) {
        say(tr("No mark can be made here: %1.").arg(why));
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool goesOn = false;
    if (source == Source::Pen && !m_lastPen.isEmpty() && now - m_lastPenAt < 20000) {
        // the next line of the same passage, underlined with a stroke of its own (also on the next page)
        const Mark *last = m_marks->mark(m_lastPen);
        const int a = qMin(from, m_lastFrom), e = qMax(to, m_lastTo);
        const int gapFrom = from > m_lastTo ? m_lastTo : to, gapTo = from > m_lastTo ? from : m_lastFrom;
        const bool touches = from <= m_lastTo && to >= m_lastFrom;
        m_bubble->commit();
        if (last && last->kind == m_kind && last->note.isEmpty() && last->ink.isEmpty() && !last->done
            && (touches || (gapTo >= gapFrom && QStringView(b->text()).mid(gapFrom, gapTo - gapFrom).trimmed().isEmpty()))) {
            goesOn = true;
            from = a;
            to = e;
        }
    }
    QList<Mark> list;
    for (const auto &s : b->spots(from, to)) {
        Mark m;
        m.kind = m_kind;
        m.document = s.document;
        m.title = s.title;
        if (!s.title)
            m.at = revision::anchorAt(b->sourceText(s.document), s.start, s.end);
        list << m;
    }
    if (list.isEmpty()) {
        say(tr("Only your own text and the titles of its documents can be marked, not what the compile format adds (page numbers, separators)."));
        return;
    }
    if (goesOn && list.size() == 1) {
        m_bubble->done();
        m_marks->remove({m_lastPen});
    }
    const QStringList ids = m_marks->add(list);
    if (ids.isEmpty())
        return;
    if (source == Source::Pen) {
        m_lastPen = ids.size() == 1 ? ids.first() : QString();
        m_lastFrom = from;
        m_lastTo = to;
        m_lastPenAt = now;
    } else {
        m_lastPen.clear();
    }
    openBubble(ids.first(), source == Source::Mouse);
}

void RevisionWindow::openBubble(const QString &id, bool typing)
{
    if (!m_marks || !m_marks->mark(id))
        return;
    m_bubble->setOnPages(m_pages->pageOfMark(id) >= 0);
    m_bubble->open(m_marks, id);
    m_pages->select(id);
    m_list->setCurrent(id);
    placeBubble();
    if (typing)
        m_bubble->focusNote();
    else
        m_pages->setFocus();
}

void RevisionWindow::showMark(const QString &id)
{
    m_pages->showMark(id);
    openBubble(id, false);
}

QRect RevisionWindow::roomForBubble() const
{
    QRect view = m_pages->viewport()->rect();
#ifdef Q_OS_ANDROID
    if (const int keys = mobile::keyboardTop(this); keys != std::numeric_limits<int>::max())
        if (const int end = m_pages->viewport()->mapFromGlobal(QPoint(0, keys)).y() - 1; end < view.bottom() && end > view.height() / 5)
            view.setBottom(end);
#endif
    return view;
}

void RevisionWindow::placeBubble()
{
    if (m_bubble->isHidden())
        return;
    const QRect view = roomForBubble();
    m_bubble->adjustSize();
    QSize s = m_bubble->sizeHint().boundedTo(view.size() - QSize(8, 8));
    QRect mark = m_pages->markRect(m_bubble->id());
    QPoint at;
    if (mark.isEmpty() || !mark.intersects(view)) {
        at = QPoint(view.right() - s.width() - 12, view.bottom() - s.height() - 12);
    } else {
        // below the passage, else above it; never on it as long as there is room
        int y = mark.bottom() + 10;
        if (y + s.height() > view.bottom() - 4)
            y = mark.top() - s.height() - 10;
        if (y < 4)
            y = view.bottom() - mark.bottom() > mark.top() ? view.bottom() - s.height() - 4 : 4;
        at = QPoint(mark.center().x() - s.width() / 2, y);
    }
    at.setX(qBound(4, at.x(), qMax(4, view.width() - s.width() - 4)));
    m_bubble->setGeometry(QRect(at, s));
    m_bubble->raise();
}

void RevisionWindow::say(const QString &text)
{
    m_message->setText(text);
    const int w = qMin(420, m_pages->width() - 20);
    const int h = m_message->heightForWidth(w) + 6;
    m_message->setGeometry((m_pages->width() - w) / 2, m_pages->height() - h - 16, w, h);
    m_message->show();
    m_message->raise();
    m_sayTimer.start(qBound(2500, int(text.size()) * 60, 9000));
}

// ---------------------------------------------------------------- the bar and the window

void RevisionWindow::updateBar()
{
    const auto *b = m_pages->book();
    const QList<int> shown = m_pages->shownPages();
    const int n = b ? b->pageCount() : 0;
    m_prev->setEnabled(!shown.isEmpty() && shown.first() > 0);
    m_next->setEnabled(!shown.isEmpty() && shown.last() + 1 < n);
    m_pageField->setEnabled(n > 0);
    if (!shown.isEmpty()) {
        QString label = b->pageLabel(m_pages->page());
        if (label.isEmpty())
            label = QString::number(m_pages->page() + 1);
        if (!m_pageField->hasFocus() || m_pageField->text().isEmpty())
            m_pageField->setText(label);
        m_pageCount->setText(tr("of %1").arg(n));
        int chapter = -1;
        for (int i = 0; i < m_chapters->count(); ++i)
            if (m_chapters->itemData(i).toInt() <= shown.last())
                chapter = i;
        m_chapters->setCurrentIndex(chapter);
    } else {
        m_pageField->clear();
        m_pageCount->clear();
    }
    for (QToolButton *z : {m_smaller, m_larger, m_whole})
        z->setEnabled(n > 0);
    m_whole->setEnabled(n > 0 && m_pages->zoom() > 0);
    const bool can = m_marks && m_marks->whyNot().isEmpty();
    m_undo->setEnabled(can && m_marks->canUndo());
    m_redo->setEnabled(can && m_marks->canRedo());
    m_undo->setToolTip(m_undo->isEnabled() ? tr("Undo: %1").arg(m_marks->undoText()) : tr("Undo"));
    m_redo->setToolTip(m_redo->isEnabled() ? tr("Redo: %1").arg(m_marks->redoText()) : tr("Redo"));
}

void RevisionWindow::updateStale()
{
    if (!m_changed || m_making || !isVisible())
        return;
    if (isActiveWindow() && m_lastTook < 1500)
        makePages();
    else
        m_stale->setVisible(m_made || m_changed);
}

void RevisionWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (!m_made && !m_making)
        QTimer::singleShot(0, this, &RevisionWindow::makePages);
    m_pages->setFocus();
}

void RevisionWindow::closeEvent(QCloseEvent *e)
{
    if (m_making) { // (the pages are being made: it closes a moment later)
        e->ignore();
        QTimer::singleShot(200, this, &QWidget::close);
        return;
    }
    m_bubble->commit();
    m_list->commitNote();
    if (m_marks)
        m_marks->flush();
    if (m_project) {
        m_project->uiState[kGeometry] = QString::fromLatin1(saveGeometry().toBase64());
        m_project->markUiStateDirty();
    }
    QWidget::closeEvent(e);
}

void RevisionWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    fitBar();
    QTimer::singleShot(0, this, &RevisionWindow::placeBubble);
}

bool RevisionWindow::event(QEvent *e)
{
    if (e->type() == QEvent::WindowActivate && m_changed && !m_making)
        m_staleTimer.start(50);
    const bool done = QWidget::event(e);
    if (e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange || e->type() == QEvent::StyleChange) { // (other letters need other room)
        m_rowNeeds.clear();
        fitBar();
    }
    return done;
}

void RevisionWindow::keyPressEvent(QKeyEvent *e)
{
    if (e->key() >= Qt::Key_1 && e->key() <= Qt::Key_5 && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        chooseKind(Kind(e->key() - Qt::Key_1));
        return;
    }
    if (e->key() == Qt::Key_Delete && !m_pages->selected().isEmpty() && m_marks && m_marks->whyNot().isEmpty()) {
        m_marks->remove({m_pages->selected()});
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        if (!m_bubble->isHidden())
            m_bubble->done();
        else if (isFullScreen())
            showNormal();
        return;
    }
    QWidget::keyPressEvent(e);
}

} // namespace qb
