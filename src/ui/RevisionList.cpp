#include "ui/RevisionList.h"

#include "core/BinderItem.h"
#include "core/Project.h"
#include "ui/Ask.h"
#include "ui/PenInput.h"
#include "ui/Theme.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QTabletEvent>
#include <QTextLayout>
#include <QToolButton>
#include <QTouchEvent>
#include <QVBoxLayout>

namespace qb {

using revision::Kind;
using revision::Mark;
using revision::Marks;

// ---------------------------------------------------------------- lines written by hand

InkNote::InkNote(QWidget *parent) : QWidget(parent), m_color(palette().color(QPalette::Text))
{
    setObjectName(QStringLiteral("revisionInk"));
    setAttribute(Qt::WA_AcceptTouchEvents);
    setAccessibleName(tr("Note written by hand"));
    setMinimumHeight(70);
}

QSize InkNote::sizeHint() const { return QSize(260, 110); }

int InkNote::points() const
{
    int n = 0;
    for (const auto &s : m_strokes)
        n += int(s.size());
    return n;
}

bool InkNote::isFull() const { return points() >= kMostPoints; }

void InkNote::setColor(const QColor &c)
{
    m_color = c;
    update();
}

void InkNote::setReadOnly(bool on) { m_readOnly = on; }

void InkNote::setInk(const QJsonObject &ink)
{
    m_strokes.clear();
    m_size = QSizeF(ink.value(QStringLiteral("w")).toDouble(), ink.value(QStringLiteral("h")).toDouble());
    for (const QJsonValue &v : ink.value(QStringLiteral("strokes")).toArray()) {
        const QJsonArray a = v.toArray();
        QVector<Point> s;
        for (int i = 0; i + 2 < a.size(); i += 3)
            s << Point{QPointF(a[i].toDouble(), a[i + 1].toDouble()), a[i + 2].toDouble() / 100};
        if (!s.isEmpty())
            m_strokes << s;
    }
    m_writing = false;
    update();
}

QJsonObject InkNote::ink() const
{
    if (m_strokes.isEmpty())
        return {};
    QJsonArray strokes;
    for (const auto &s : m_strokes) {
        QJsonArray a;
        for (const Point &p : s)
            a << qRound(p.at.x()) << qRound(p.at.y()) << qRound(p.pressure * 100);
        strokes << a;
    }
    return QJsonObject{{QStringLiteral("w"), qRound(m_size.width())}, {QStringLiteral("h"), qRound(m_size.height())}, {QStringLiteral("strokes"), strokes}};
}

void InkNote::clear()
{
    if (m_strokes.isEmpty())
        return;
    m_strokes.clear();
    m_size = {};
    update();
    emit changed();
}

void InkNote::undoStroke()
{
    if (m_strokes.isEmpty())
        return;
    m_strokes.removeLast();
    update();
    emit changed();
}

void InkNote::paint(QPainter *p, const QRectF &in, const QJsonObject &ink, const QColor &color)
{
    const QSizeF size(ink.value(QStringLiteral("w")).toDouble(), ink.value(QStringLiteral("h")).toDouble());
    if (size.width() <= 0 || size.height() <= 0)
        return;
    const double f = qMin(1.0, qMin(in.width() / size.width(), in.height() / size.height()));
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(in.topLeft());
    p->scale(f, f);
    for (const QJsonValue &v : ink.value(QStringLiteral("strokes")).toArray()) {
        const QJsonArray a = v.toArray();
        for (int i = 3; i + 2 < a.size(); i += 3) {
            p->setPen(QPen(color, 1.2 + 1.6 * a[i + 2].toDouble() / 100, Qt::SolidLine, Qt::RoundCap));
            p->drawLine(QPointF(a[i - 3].toDouble(), a[i - 2].toDouble()), QPointF(a[i].toDouble(), a[i + 1].toDouble()));
        }
        if (a.size() == 3) {
            p->setPen(QPen(color, 2.4, Qt::SolidLine, Qt::RoundCap));
            p->drawPoint(QPointF(a[0].toDouble(), a[1].toDouble()));
        }
    }
    p->restore();
}

void InkNote::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(palette().color(QPalette::Mid), 1));
    p.setBrush(palette().color(QPalette::Base));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    if (m_strokes.isEmpty()) {
        p.setPen(palette().color(QPalette::PlaceholderText));
        p.drawText(rect().adjusted(8, 4, -8, -4), Qt::AlignCenter | Qt::TextWordWrap, tr("Write here with the pen, a finger, or the mouse"));
        return;
    }
    paint(&p, QRectF(rect()), ink(), m_color);
}

void InkNote::down(const QPointF &p, double pressure)
{
    if (m_readOnly || isFull())
        return;
    if (m_strokes.isEmpty())
        m_size = size();
    // (written on in a larger or smaller field: the older strokes are shown smaller there, the new ones are put into their measure)
    m_strokes << QVector<Point>{};
    m_writing = true;
    move(p, pressure);
}

void InkNote::move(const QPointF &p, double pressure)
{
    if (!m_writing)
        return;
    const double f = m_size.width() > 0 ? qMin(1.0, qMin(width() / m_size.width(), height() / m_size.height())) : 1.0;
    const QPointF at = QPointF(qBound(0.0, p.x(), double(width())), qBound(0.0, p.y(), double(height()))) / f;
    QVector<Point> &s = m_strokes.last();
    if (!s.isEmpty() && std::hypot(s.last().at.x() - at.x(), s.last().at.y() - at.y()) < 2)
        return;
    if (isFull())
        return;
    s << Point{at, pressure <= 0 ? 0.5 : pressure};
    m_size = m_size.expandedTo(QSizeF(at.x() + 1, at.y() + 1));
    update();
}

void InkNote::up()
{
    if (!m_writing)
        return;
    m_writing = false;
    update();
    emit changed();
}

bool InkNote::event(QEvent *e)
{
    switch (e->type()) {
    case QEvent::TabletPress:
    case QEvent::TabletMove:
    case QEvent::TabletRelease: {
        auto *t = static_cast<QTabletEvent *>(e);
        PenInput::instance().feedTablet(t);
        if (e->type() == QEvent::TabletPress)
            down(t->position(), t->pressure());
        else if (e->type() == QEvent::TabletMove)
            move(t->position(), t->pressure());
        else
            up();
        e->accept();
        return true;
    }
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel: {
        auto *t = static_cast<QTouchEvent *>(e);
        e->accept();
        if (PenInput::instance().inUse(1000))
            return true; // (the hand that holds the pen)
        if (e->type() == QEvent::TouchCancel || t->points().isEmpty()) {
            up();
            return true;
        }
        const QEventPoint &p = t->points().first();
        if (p.state() == QEventPoint::Pressed)
            down(p.position(), 0.5);
        else if (p.state() == QEventPoint::Released)
            up();
        else
            move(p.position(), 0.5);
        return true;
    }
    default: break;
    }
    return QWidget::event(e);
}

void InkNote::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && e->source() == Qt::MouseEventNotSynthesized)
        down(e->position(), 0.5);
}
void InkNote::mouseMoveEvent(QMouseEvent *e)
{
    if (e->source() == Qt::MouseEventNotSynthesized)
        move(e->position(), 0.5);
}
void InkNote::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->source() == Qt::MouseEventNotSynthesized)
        up();
}

// ---------------------------------------------------------------- an item of the list

namespace {

enum Data { Id = Qt::UserRole, KindOf, Passage, Note, Was, Gone, Done, Page, HasInk, Heading };

QString oneLine(QString t)
{
    t.replace(QLatin1Char('\n'), QLatin1Char(' '));
    t.replace(QChar::ObjectReplacementCharacter, QChar(0x25a1));
    return t.simplified();
}

// a text in at most `lines` lines; its height
double drawWrapped(QPainter *p, const QString &text, const QFont &font, const QRectF &in, int lines)
{
    QTextLayout l(text, font);
    QTextOption o;
    o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    l.setTextOption(o);
    const QFontMetricsF fm(font);
    double y = 0;
    l.beginLayout();
    for (int i = 0; i < lines; ++i) {
        QTextLine line = l.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(in.width());
        line.setPosition(QPointF(0, 0));
        if (p) {
            if (i == lines - 1 && line.textStart() + line.textLength() < text.size())
                p->drawText(QPointF(in.left(), in.top() + y + fm.ascent()), fm.elidedText(text.mid(line.textStart(), 400), Qt::ElideRight, in.width()));
            else
                p->drawText(QPointF(in.left(), in.top() + y + fm.ascent()), text.mid(line.textStart(), line.textLength()));
        }
        y += fm.lineSpacing();
    }
    l.endLayout();
    return y;
}

class ItemLook : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    double lay(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i, const QRectF &r) const
    {
        const bool heading = i.data(Heading).toBool();
        QFont f = o.font;
        const bool on = o.state & QStyle::State_Selected;
        const QPalette &pal = o.palette;
        const QColor text = pal.color(on ? QPalette::HighlightedText : QPalette::Text);
        QColor weak = text;
        weak.setAlpha(165);
        double y = r.top() + 6;
        const double left = r.left() + (heading ? 6 : 16), width = r.right() - 8 - left;
        if (heading) {
            f.setBold(true);
            if (p) {
                p->setPen(pal.color(QPalette::Text));
                p->setFont(f);
            }
            return y + drawWrapped(p, i.data(Qt::DisplayRole).toString(), f, QRectF(left, y, width, 100), 1) + 3 - r.top();
        }
        const Kind kind = Kind(i.data(KindOf).toInt());
        const bool done = i.data(Done).toBool(), gone = i.data(Gone).toBool();
        QFont small = f;
        if (f.pointSizeF() > 0)
            small.setPointSizeF(f.pointSizeF() * 0.86);
        else
            small.setPixelSize(qMax(1, int(f.pixelSize() * 0.86)));
        const QFontMetricsF sm(small);
        if (p) {
            // the kind: its color at the side and its name (a color alone says nothing to some eyes)
            p->setPen(Qt::NoPen);
            p->setBrush(done ? QColor(0xa8, 0xa8, 0xa8) : revision::kindLine(kind));
            p->drawRoundedRect(QRectF(r.left() + 5, r.top() + 5, 4, r.height() - 10), 2, 2);
            p->setFont(small);
            p->setPen(weak);
            QString head = revision::kindName(kind);
            if (done)
                head += QStringLiteral(" \u00b7 ") + RevisionList::tr("Done", "a mark");
            p->drawText(QPointF(left, y + sm.ascent()), head);
            const QString page = i.data(Page).toString();
            if (!page.isEmpty()) {
                const QString t = RevisionList::tr("page %1").arg(page);
                p->drawText(QPointF(r.right() - 8 - sm.horizontalAdvance(t), y + sm.ascent()), t);
            }
        }
        y += sm.lineSpacing() + 1;
        if (p) {
            QFont body = f;
            body.setStrikeOut(done || kind == Kind::Cut);
            p->setFont(body);
            p->setPen(done ? weak : text);
        }
        y += drawWrapped(p, i.data(Passage).toString(), f, QRectF(left, y, width, 200), 2);
        auto line = [&](const QString &t, const QFont &font, const QColor &c, int most) {
            if (t.isEmpty())
                return;
            if (p) {
                p->setFont(font);
                p->setPen(c);
            }
            y += drawWrapped(p, t, font, QRectF(left, y + 1, width, 200), most) + 1;
        };
        if (gone)
            line(RevisionList::tr("These words are not in the text any more."), small, weak, 2);
        else
            line(i.data(Was).toString(), small, weak, 1);
        QFont note = f;
        note.setItalic(true);
        line(i.data(Note).toString(), note, text, 3);
        if (i.data(HasInk).toBool())
            line(RevisionList::tr("With a note written by hand"), small, weak, 1);
        return y + 6 - r.top();
    }

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &i) const override
    {
        QStyleOptionViewItem o = option;
        initStyleOption(&o, i);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (!i.data(Heading).toBool()) {
            if (o.state & QStyle::State_Selected)
                p->fillRect(o.rect, o.palette.color(QPalette::Highlight));
            else if (o.state & QStyle::State_MouseOver) {
                QColor c = o.palette.color(QPalette::Highlight);
                c.setAlpha(35);
                p->fillRect(o.rect, c);
            }
            QColor c = o.palette.color(QPalette::Text);
            c.setAlpha(30);
            p->fillRect(QRectF(o.rect.left() + 16, o.rect.bottom(), o.rect.width() - 24, 1), c);
        }
        lay(p, o, i, QRectF(o.rect));
        p->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &i) const override
    {
        QStyleOptionViewItem o = option;
        initStyleOption(&o, i);
        const auto *list = qobject_cast<const QListWidget *>(option.widget);
        const int w = list ? list->viewport()->width() : 260;
        return QSize(60, qCeil(lay(nullptr, o, i, QRectF(0, 0, w, 1000))));
    }
};

} // namespace

// ---------------------------------------------------------------- the list

RevisionList::RevisionList(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("revisionList"));
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(4, 4, 4, 4);
    l->setSpacing(4);

    auto *top = new QHBoxLayout;
    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("revisionCount"));
    m_count->setWordWrap(true);
    top->addWidget(m_count, 1);
    m_filter = new QToolButton(this);
    m_filter->setObjectName(QStringLiteral("revisionFilter"));
    m_filter->setText(tr("Show"));
    m_filter->setToolTip(tr("What the list shows"));
    m_filter->setPopupMode(QToolButton::InstantPopup);
    m_filter->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_filter->setAutoRaise(true);
    auto *menu = new QMenu(m_filter);
    for (Kind k : revision::allKinds()) {
        QPixmap sign(16, 16);
        sign.fill(Qt::transparent);
        QPainter p(&sign);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(revision::kindLine(k));
        p.drawEllipse(3, 3, 10, 10);
        p.end();
        QAction *a = menu->addAction(QIcon(sign), revision::kindName(k));
        a->setObjectName(QStringLiteral("revisionShow_") + revision::kindKey(k));
        a->setCheckable(true);
        a->setChecked(true);
        connect(a, &QAction::toggled, this, [this, menu] {
            QSet<int> on;
            const auto all = revision::allKinds();
            for (Kind each : all)
                if (menu->findChild<QAction *>(QStringLiteral("revisionShow_") + revision::kindKey(each))->isChecked())
                    on.insert(int(each));
            setKinds(on.size() == all.size() ? QSet<int>() : on.isEmpty() ? QSet<int>{-1} : on);
        });
    }
    menu->addSeparator();
    QAction *done = menu->addAction(tr("Done Items"));
    done->setObjectName(QStringLiteral("revisionShowDone"));
    done->setCheckable(true);
    connect(done, &QAction::toggled, this, &RevisionList::setShowDone);
    menu->addSeparator();
    QAction *clear = menu->addAction(tr("Delete Done Items\u2026"));
    clear->setObjectName(QStringLiteral("revisionDeleteDone"));
    connect(menu, &QMenu::aboutToShow, this, [this, clear] {
        clear->setEnabled(m_marks && m_marks->whyNot().isEmpty() && m_marks->openCount() < m_marks->count());
    });
    connect(clear, &QAction::triggered, this, [this] {
        if (!m_marks)
            return;
        QStringList ids;
        for (const Mark &m : m_marks->all())
            if (m.done)
                ids << m.id;
        if (ids.isEmpty())
            return;
        if (ask::confirm(window(), tr("Delete Done Items"), tr("Delete %n item(s) that (is|are) done? The text stays as it is.", nullptr, int(ids.size())), tr("Delete")) && m_marks)
            m_marks->remove(ids, tr("Delete Done Items"));
    });
    m_filter->setMenu(menu);
    top->addWidget(m_filter);
    l->addLayout(top);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("revisionItems"));
    m_list->setAccessibleName(tr("To-do list of the revision"));
    m_list->setItemDelegate(new ItemLook(m_list));
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMouseTracking(true);
    m_list->setFrameShape(QFrame::NoFrame);
#ifndef Q_OS_ANDROID // (there every list scrolls under a finger: android/MobileTouch.cpp; the two together scrolled it twice as far)
    QScroller::grabGesture(m_list->viewport(), QScroller::TouchGesture);
#endif
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *now) {
        if (!m_filling && now && !now->data(Id).toString().isEmpty())
            choose(now->data(Id).toString());
    });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *now) {
        // (the chosen one once more: its place again)
        if (now && now->data(Id).toString() == m_current && !m_current.isEmpty())
            emit goTo(m_current);
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *now) {
        if (now && !now->data(Id).toString().isEmpty())
            emit toText(now->data(Id).toString());
    });
    m_list->installEventFilter(this);
    l->addWidget(m_list, 1);
    m_empty = new QLabel(this);
    m_empty->setObjectName(QStringLiteral("revisionEmpty"));
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_empty->setMargin(8);
    l->addWidget(m_empty, 1);

    m_detail = new QWidget(this);
    auto *d = new QVBoxLayout(m_detail);
    d->setContentsMargins(0, 0, 0, 0);
    d->setSpacing(4);
    m_was = new QLabel(m_detail);
    m_was->setObjectName(QStringLiteral("revisionWas"));
    m_was->setWordWrap(true);
    m_was->setTextFormat(Qt::PlainText);
    m_was->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_was->setFrameShape(QFrame::StyledPanel);
    m_was->setMargin(5);
    d->addWidget(m_was);
    m_note = new QPlainTextEdit(m_detail);
    m_note->setObjectName(QStringLiteral("revisionNote"));
    m_note->setPlaceholderText(tr("Note"));
    m_note->setAccessibleName(tr("Note"));
    m_note->setTabChangesFocus(true);
    m_note->setFixedHeight(64);
    m_note->installEventFilter(this);
    m_noteTimer.setSingleShot(true);
    m_noteTimer.setInterval(1200);
    connect(&m_noteTimer, &QTimer::timeout, this, &RevisionList::commitNote);
    connect(m_note, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_filling)
            m_noteTimer.start();
    });
    d->addWidget(m_note);
    m_ink = new InkNote(m_detail);
    m_ink->setReadOnly(true);
    m_ink->setObjectName(QStringLiteral("revisionListInk"));
    m_ink->setFixedHeight(80);
    d->addWidget(m_ink);
    auto *row = new QHBoxLayout;
    row->setSpacing(4);
    m_prev = new QPushButton(tr("Back", "the item before"), m_detail);
    m_prev->setObjectName(QStringLiteral("revisionPrev"));
    m_prev->setToolTip(tr("To the item before"));
    m_next = new QPushButton(tr("Next", "the next item"), m_detail);
    m_next->setObjectName(QStringLiteral("revisionNext"));
    m_next->setToolTip(tr("To the next item; this one stays open"));
    m_done = new QPushButton(m_detail);
    m_done->setObjectName(QStringLiteral("revisionDoneNext"));
    for (QPushButton *b : {m_prev, m_next, m_done}) {
        b->setAutoDefault(false);
        b->setFocusPolicy(Qt::NoFocus); // (the keyboard stays in the text that is being worked on)
        b->setMinimumWidth(30);
    }
    row->addWidget(m_prev);
    row->addWidget(m_next);
    row->addWidget(m_done, 1);
    d->addLayout(row);
    l->addWidget(m_detail);
    connect(m_prev, &QPushButton::clicked, this, [this] { step(true); });
    connect(m_next, &QPushButton::clicked, this, [this] { step(false); });
    connect(m_done, &QPushButton::clicked, this, &RevisionList::doneAndNext);
#ifdef Q_OS_ANDROID
    for (QWidget *b : std::initializer_list<QWidget *>{m_filter, m_prev, m_next, m_done}) // (large enough for a finger)
        b->setMinimumSize(32, 32);
#endif
    refresh();
}

void RevisionList::setMarks(Project *project, Marks *marks)
{
    if (m_marks == marks && m_project == project)
        return;
    commitNote();
    if (m_marks)
        disconnect(m_marks, nullptr, this, nullptr);
    m_project = project;
    m_marks = marks;
    m_current.clear();
    if (marks) {
        connect(marks, &Marks::changed, this, &RevisionList::refresh);
        connect(marks, &Marks::moved, this, [this](const QString &document) {
            for (int i = 0; i < m_list->count(); ++i)
                if (const Mark *m = m_marks->mark(m_list->item(i)->data(Id).toString()); m && m->document == document)
                    updateItem(m_list->item(i), *m);
            if (const Mark *m = m_marks->mark(m_current); m && m->document == document)
                showDetail();
        });
    }
    refresh();
}

void RevisionList::setPageOf(std::function<QString(const QString &)> f)
{
    m_pageOf = std::move(f);
    refresh();
}

void RevisionList::setCompact(bool on)
{
    m_compact = on;
    showDetail();
}

bool RevisionList::wanted(const Mark &m) const
{
    return (m_showDone || !m.done || m.id == m_current) && (m_kinds.isEmpty() || m_kinds.contains(int(m.kind)));
}

void RevisionList::setShowDone(bool on)
{
    if (m_showDone == on)
        return;
    m_showDone = on;
    if (QAction *a = m_filter->menu()->findChild<QAction *>(QStringLiteral("revisionShowDone")))
        a->setChecked(on);
    refresh();
    emit showDoneChanged(on);
}

void RevisionList::setKinds(const QSet<int> &kinds)
{
    m_kinds = kinds;
    QFont f = m_filter->font();
    f.setBold(!kinds.isEmpty());
    m_filter->setFont(f); // (the list leaves something out)
    refresh();
}

QStringList RevisionList::shown() const
{
    QStringList out;
    for (int i = 0; i < m_list->count(); ++i)
        if (const QString id = m_list->item(i)->data(Id).toString(); !id.isEmpty())
            out << id;
    return out;
}

void RevisionList::updateItem(QListWidgetItem *it, const Mark &m)
{
    const QString title = [&] {
        const BinderItem *b = m_project ? m_project->item(m.document) : nullptr;
        return b ? b->title : QString();
    }();
    const auto set = [it](int role, const QVariant &v) {
        if (it->data(role) != v)
            it->setData(role, v);
    };
    set(KindOf, int(m.kind));
    set(Passage, m.title ? tr("Title: %1").arg(title) : oneLine((m.gone ? m.original : m.at.passage).left(400)));
    set(Note, oneLine(m.note.left(600)));
    set(Was, m.rewritten() && !m.gone ? tr("Was: %1").arg(oneLine(m.original.left(200))) : QString());
    set(Gone, m.gone);
    set(Done, m.done);
    set(HasInk, !m.ink.isEmpty());
    set(Page, m_pageOf ? m_pageOf(m.id) : QString());
    set(Qt::AccessibleTextRole, QStringLiteral("%1: %2. %3").arg(revision::kindName(m.kind), it->data(Passage).toString(), m.note));
}

void RevisionList::updateCount()
{
    const int all = m_marks ? m_marks->count() : 0, open = m_marks ? m_marks->openCount() : 0;
    m_count->setText(all == 0 ? QString() : open == 0 ? tr("All done (%1)").arg(all) : tr("%1 open, %2 done").arg(open).arg(all - open));
    if (m_marks && !m_marks->unreadable().isEmpty())
        m_count->setText(m_count->text() + QLatin1Char('\n') + tr("%n mark(s) could not be read: (its file is|their files are) damaged.", nullptr, int(m_marks->unreadable().size())));
}

void RevisionList::refresh()
{
    m_filling = true;
    const int at = m_list->verticalScrollBar()->value();
    m_list->clear();
    QListWidgetItem *current = nullptr;
    if (m_marks && m_project) {
        QString document;
        for (const QString &id : m_marks->inOrder()) {
            const Mark *m = m_marks->mark(id);
            if (!m || !wanted(*m))
                continue;
            if (m->document != document || m_list->count() == 0) {
                document = m->document;
                const BinderItem *b = m_project->item(document);
                QString head;
                if (!b) {
                    head = tr("Not in the project any more");
                } else {
                    QStringList path{b->title};
                    for (const BinderItem *p = b->parent; p && p->parent && !p->isRootFolder(); p = p->parent)
                        path.prepend(p->title);
                    head = path.join(QStringLiteral(" \u203a "));
                    if (m_marks->homeOf(*m) == Marks::Home::Trash)
                        head = tr("In the Trash: %1").arg(head);
                }
                auto *h = new QListWidgetItem(head, m_list);
                h->setData(Heading, true);
                h->setFlags(Qt::NoItemFlags);
            }
            auto *it = new QListWidgetItem(m_list);
            it->setData(Id, id);
            updateItem(it, *m);
            if (id == m_current)
                current = it;
        }
    }
    if (current)
        m_list->setCurrentItem(current);
    else if (!m_current.isEmpty() && (!m_marks || !m_marks->mark(m_current)))
        m_current.clear();
    m_list->doItemsLayout();
    m_list->verticalScrollBar()->setValue(at);
    m_filling = false;
    const bool any = m_list->count() > 0;
    m_list->setVisible(any);
    m_empty->setVisible(!any);
    if (!any)
        m_empty->setText(!m_marks || m_marks->count() == 0
                             ? tr("No marks yet. Open the book with Project > Revision Pass and mark passages with the pen, the mouse, or a finger; every mark becomes an item here.")
                         : m_marks->openCount() == 0 ? tr("Everything is done. \"Show\" brings the done items back.")
                                                     : tr("No item of the kinds that are shown."));
    updateCount();
    showDetail();
}

void RevisionList::showDetail()
{
    const Mark *m = m_marks ? m_marks->mark(m_current) : nullptr;
    m_detail->setVisible(m != nullptr);
    if (!m)
        return;
    const bool filling = m_filling;
    m_filling = true;
    const bool was = !m_compact && (m->rewritten() || m->gone) && !m->original.isEmpty();
    m_was->setVisible(was);
    if (was) {
        QString t = m->original.left(1200);
        if (t.size() < m->original.size())
            t += QStringLiteral(" ...");
        m_was->setText(tr("Was: %1").arg(t));
    }
    if (!m_note->hasFocus() && !m_noteTimer.isActive() && m_note->toPlainText() != m->note)
        m_note->setPlainText(m->note);
    m_note->setVisible(!m_compact);
    m_ink->setVisible(!m_compact && !m->ink.isEmpty());
    if (!m->ink.isEmpty())
        m_ink->setInk(m->ink);
    const bool can = m_marks->whyNot().isEmpty();
    m_note->setReadOnly(!can);
    m_done->setEnabled(can);
    m_done->setText(m->done ? tr("Open Again") : tr("Done, Next"));
    m_done->setToolTip(m->done ? tr("This item is not done yet") : tr("This item is done; on to the next one"));
    const QStringList ids = shown();
    m_prev->setEnabled(ids.size() > 1);
    m_next->setEnabled(ids.size() > 1);
    m_filling = filling;
}

void RevisionList::choose(const QString &id)
{
    if (id == m_current)
        return;
    commitNote();
    const QString before = m_current;
    m_current = id;
    {
        QSignalBlocker quiet(m_note);
        m_note->setPlainText(m_marks && m_marks->mark(id) ? m_marks->mark(id)->note : QString());
    }
    // (a done item was shown only as long as it was chosen)
    const Mark *b = m_marks ? m_marks->mark(before) : nullptr;
    if (b && !wanted(*b))
        QTimer::singleShot(0, this, &RevisionList::refresh);
    emit currentChanged();
    showDetail();
    emit goTo(id);
}

void RevisionList::setCurrent(const QString &id)
{
    if (id == m_current)
        return;
    commitNote();
    m_current = id;
    {
        QSignalBlocker quiet(m_note);
        m_note->setPlainText(m_marks && m_marks->mark(id) ? m_marks->mark(id)->note : QString());
    }
    refresh();
    emit currentChanged();
    if (QListWidgetItem *it = m_list->currentItem(); it && !id.isEmpty())
        m_list->scrollToItem(it);
}

void RevisionList::step(bool back)
{
    const QStringList ids = shown();
    if (ids.isEmpty())
        return;
    const int i = int(ids.indexOf(m_current)), n = int(ids.size());
    const QString to = ids[i < 0 ? (back ? n - 1 : 0) : (i + (back ? n - 1 : 1)) % n];
    for (int k = 0; k < m_list->count(); ++k)
        if (m_list->item(k)->data(Id).toString() == to) {
            m_list->setCurrentRow(k);
            m_list->scrollToItem(m_list->item(k));
            return;
        }
}

void RevisionList::doneAndNext()
{
    const Mark *m = m_marks ? m_marks->mark(m_current) : nullptr;
    if (!m)
        return;
    commitNote();
    const QString id = m_current;
    if (m->done) {
        m_marks->setDone(id, false);
        return;
    }
    // the next one that is open, in the order of the list and then from its beginning
    const QStringList ids = shown();
    const int i = int(ids.indexOf(id)), n = int(ids.size());
    QString next;
    for (int k = 1; k < n && next.isEmpty(); ++k)
        if (const Mark *o = m_marks->mark(ids[(i + k) % n]); o && !o->done)
            next = o->id;
    m_marks->setDone(id, true);
    if (next.isEmpty()) {
        setCurrent(QString());
        return;
    }
    for (int k = 0; k < m_list->count(); ++k)
        if (m_list->item(k)->data(Id).toString() == next) {
            m_list->setCurrentRow(k);
            m_list->scrollToItem(m_list->item(k));
            return;
        }
}

void RevisionList::commitNote()
{
    m_noteTimer.stop();
    if (m_compact || !m_marks || m_current.isEmpty())
        return;
    const QString t = m_note->toPlainText().trimmed();
    const Mark *m = m_marks->mark(m_current);
    if (m && m->note != t && m_marks->whyNot().isEmpty())
        m_marks->change(m_current, [t](Mark &x) { x.note = t; }, tr("Note"));
}

bool RevisionList::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_note && e->type() == QEvent::FocusOut)
        commitNote();
    if (o == m_list && e->type() == QEvent::KeyPress) {
        const int k = static_cast<QKeyEvent *>(e)->key();
        if ((k == Qt::Key_Return || k == Qt::Key_Enter) && !m_current.isEmpty()) {
            emit toText(m_current);
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void RevisionList::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (!e->spontaneous()) // (a window that is minimized or comes back changes nothing)
        emit shownChanged(true);
}

void RevisionList::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    // the flat button stands on the strips of the inspector, which can have a color of their own in a project: its text is read on them
    if (e->type() == QEvent::PaletteChange && m_filter->palette().color(QPalette::ButtonText) != palette().color(QPalette::WindowText)) {
        QPalette p = m_filter->palette();
        p.setColor(QPalette::ButtonText, palette().color(QPalette::WindowText));
        m_filter->setPalette(p);
    }
}

void RevisionList::hideEvent(QHideEvent *e)
{
    commitNote();
    QWidget::hideEvent(e);
    if (!e->spontaneous())
        emit shownChanged(false);
}

} // namespace qb
