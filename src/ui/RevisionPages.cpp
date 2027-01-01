#include "ui/RevisionPages.h"

#include "ui/PenInput.h"
#include "ui/Theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QScrollBar>
#include <QTabletEvent>
#include <QTouchEvent>
#include <QWheelEvent>
#include <QtMath>

namespace qb {

using compile::PageBook;
using revision::Kind;
using revision::Mark;

namespace {
constexpr double kEdge = 14;       // pixels around the pages
constexpr double kTapPx = 9;       // a pointer that moved less has only tapped
constexpr double kNatural = 96 / 25.4;
constexpr double kLargest = 5;     // times the natural size
constexpr int kKept = 6;           // pages kept as pictures
constexpr double kMostPixels = 12e6; // a page that is larger is not kept: what is to be seen of it is painted each time
constexpr double kKeptPixels = 36e6; // all of them together (4 bytes a pixel)

QColor paper() { return theme::isDark() ? QColor(0xe9, 0xe6, 0xdf) : QColor(0xff, 0xff, 0xff); }
} // namespace

RevisionPages::RevisionPages(QWidget *parent) : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("revisionPages"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->ungrabGesture(Qt::PanGesture); // (Qt's own, with two fingers, which touch() sees to: the page went twice as far as they did)
    viewport()->setAttribute(Qt::WA_AcceptTouchEvents);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    setAccessibleName(tr("The pages of the book"));
    m_prepare.setSingleShot(true);
    m_prepare.setInterval(150);
    connect(&m_prepare, &QTimer::timeout, this, &RevisionPages::prepareNext);
    m_edge.setSingleShot(true);
    m_edge.setInterval(700);
    connect(&m_edge, &QTimer::timeout, this, [this] {
        if (m_doing != Doing::Marking || !m_book)
            return;
        const int last = shownPages().last();
        if (last + 1 >= m_book->pageCount())
            return;
        const int keep = m_anchor;
        setPage(last + 1);
        m_anchor = keep;
    });
}

// ---------------------------------------------------------------- what is shown

void RevisionPages::setBook(std::shared_ptr<PageBook> book)
{
    // stay where the reader is: at the passage of the page's first line
    PageBook::Spot at;
    bool have = false;
    if (m_book && book)
        for (const PageBook::Line &l : m_book->lines(m_page)) {
            const auto s = m_book->spots(l.from, l.to);
            if (!s.isEmpty()) {
                at = s.first();
                have = true;
                break;
            }
        }
    m_book = std::move(book);
    m_pixmaps.clear();
    pointerCancel();
    m_from = m_to = -1;
    if (m_book) {
        m_page = qBound(0, m_page, qMax(0, m_book->pageCount() - 1));
        if (have) {
            // (the text can be longer or shorter now: the nearest place of the document)
            const QString now = m_book->sourceText(at.document);
            if (!at.title) {
                at.start = qMin(at.start, qMax(0, int(now.size()) - 1));
                at.end = qMin(qMax(at.start + 1, at.end), int(now.size()));
            }
            const auto places = m_book->places(at);
            if (!places.isEmpty())
                if (const int p = m_book->pageOf(places.first().first); p >= 0)
                    m_page = p;
        }
    }
    relayout();
    refreshMarks();
    emit pageChanged();
}

void RevisionPages::setMarks(revision::Marks *marks)
{
    if (m_marks)
        disconnect(m_marks, nullptr, this, nullptr);
    m_marks = marks;
    if (marks) {
        connect(marks, &revision::Marks::changed, this, &RevisionPages::refreshMarks);
        connect(marks, &revision::Marks::moved, this, &RevisionPages::refreshMarks);
    }
    refreshMarks();
}

bool RevisionPages::isShown(const Mark &m) const { return m_showDone || !m.done || m.id == m_selected; }

void RevisionPages::refreshMarks()
{
    m_on.clear();
    if (m_book && m_marks)
        for (const Mark &m : m_marks->all()) {
            if (!isShown(m))
                continue;
            PageBook::Spot spot{m.document, m.title, 0, 0};
            if (!m.title) {
                // the pages can be older than the text: the passage is looked for in the text that they were made of
                const QString text = m_book->sourceText(m.document);
                if (text.isEmpty())
                    continue;
                const bool same = !m.gone && QStringView(text).mid(m.at.start, m.at.end - m.at.start) == m.at.passage;
                spot.start = m.at.start;
                spot.end = m.at.end;
                if (!same) {
                    revision::Place p = revision::find(text, m.at);
                    if (p.how != revision::Place::Exact && !m.original.isEmpty() && m.original != m.at.passage) {
                        revision::Anchor first = m.at;
                        first.passage = m.original;
                        if (const revision::Place q = revision::find(text, first); q.how == revision::Place::Exact)
                            p = q;
                    }
                    if (p.how == revision::Place::Gone)
                        continue;
                    spot.start = p.start;
                    spot.end = p.end;
                }
            }
            OnPage o;
            o.id = m.id;
            o.places = m_book->places(spot);
            for (const auto &r : std::as_const(o.places)) {
                const int first = m_book->pageOf(r.first);
                if (first < 0)
                    continue;
                if (o.first < 0 || first < o.first)
                    o.first = first;
                for (int p = first; p < m_book->pageCount(); ++p) {
                    const QList<QRectF> a = m_book->area(p, r.first, r.second);
                    if (a.isEmpty())
                        break;
                    o.areas[p] += a;
                }
            }
            if (o.first >= 0)
                m_on << o;
        }
    viewport()->update();
}

QList<int> RevisionPages::shownPages() const
{
    if (!m_book || m_book->pageCount() == 0)
        return {};
    const QSizeF mm = m_book->sheetMm();
    const QSizeF room(viewport()->width() - 2 * kEdge, viewport()->height() - 2 * kEdge);
    // an open book when two pages side by side are at least nearly as large as one alone
    const double one = qMin(room.width() / mm.width(), room.height() / mm.height());
    const double two = qMin(room.width() / (2 * mm.width() + 2), room.height() / mm.height());
    if (m_zoom > 0 ? room.width() < (2 * mm.width() + 2) * m_zoom * kNatural : two < one * 0.85)
        return {m_page};
    const int n = m_book->pageCount();
    if (m_book->leftHand(m_page))
        return m_page + 1 < n && !m_book->leftHand(m_page + 1) ? QList<int>{m_page, m_page + 1} : QList<int>{m_page};
    return m_page > 0 && m_book->leftHand(m_page - 1) ? QList<int>{m_page - 1, m_page} : QList<int>{m_page};
}

QSizeF RevisionPages::spreadMm() const
{
    const QSizeF mm = m_book ? m_book->sheetMm() : QSizeF(150, 220);
    // (a single right or left page of a book that is shown open keeps its half)
    const QSizeF room(viewport()->width() - 2 * kEdge, viewport()->height() - 2 * kEdge);
    const double one = qMin(room.width() / mm.width(), room.height() / mm.height());
    const double two = qMin(room.width() / (2 * mm.width() + 2), room.height() / mm.height());
    const bool open = m_zoom > 0 ? room.width() >= (2 * mm.width() + 2) * m_zoom * kNatural : two >= one * 0.85;
    return open ? QSizeF(2 * mm.width() + 2, mm.height()) : mm;
}

void RevisionPages::relayout()
{
    const QSizeF mm = spreadMm();
    const QSizeF room(qMax(50.0, viewport()->width() - 2 * kEdge), qMax(50.0, viewport()->height() - 2 * kEdge));
    const double scale = m_zoom > 0 ? m_zoom * kNatural : qMin(room.width() / mm.width(), room.height() / mm.height());
    if (!qFuzzyCompare(scale, m_scale)) {
        m_scale = scale;
        m_pixmaps.clear();
    }
    const QSizeF px = mm * m_scale;
    horizontalScrollBar()->setRange(0, qMax(0, qCeil(px.width() + 2 * kEdge - viewport()->width() - 1)));
    verticalScrollBar()->setRange(0, qMax(0, qCeil(px.height() + 2 * kEdge - viewport()->height() - 1)));
    horizontalScrollBar()->setPageStep(viewport()->width());
    verticalScrollBar()->setPageStep(viewport()->height());
    horizontalScrollBar()->setSingleStep(24);
    verticalScrollBar()->setSingleStep(24);
    viewport()->update();
    m_prepare.start();
}

QRectF RevisionPages::pageRect(int page) const
{
    const QList<int> shown = shownPages();
    if (!m_book || !shown.contains(page))
        return {};
    const QSizeF all = spreadMm(), mm = m_book->sheetMm();
    const QSizeF px = all * m_scale;
    double x = qMax(kEdge, (viewport()->width() - px.width()) / 2) - horizontalScrollBar()->value() + m_swipe;
    const double y = qMax(kEdge, (viewport()->height() - px.height()) / 2) - verticalScrollBar()->value();
    if (all.width() > mm.width() * 1.5 && !m_book->leftHand(page))
        x += (mm.width() + 2) * m_scale;
    return QRectF(QPointF(x, y), mm * m_scale);
}

QPointF RevisionPages::toView(int page, const QPointF &mm) const { return pageRect(page).topLeft() + mm * m_scale; }
QPointF RevisionPages::toMm(int page, const QPointF &pos) const { return (pos - pageRect(page).topLeft()) / m_scale; }

int RevisionPages::pageAt(const QPointF &pos) const
{
    int best = -1;
    double away = 0;
    for (int p : shownPages()) {
        const QRectF r = pageRect(p);
        const double d = pos.x() < r.left() ? r.left() - pos.x() : pos.x() > r.right() ? pos.x() - r.right() : 0;
        if (best < 0 || d < away) {
            best = p;
            away = d;
        }
    }
    return best;
}

int RevisionPages::placeAt(const QPointF &pos, double reachMm) const
{
    const int p = pageAt(pos);
    return p < 0 ? -1 : m_book->placeAt(p, toMm(p, pos), reachMm);
}

void RevisionPages::setPage(int page)
{
    if (!m_book || m_book->pageCount() == 0)
        return;
    page = qBound(0, page, m_book->pageCount() - 1);
    if (page == m_page)
        return;
    m_page = page;
    m_swipe = 0;
    verticalScrollBar()->setValue(0);
    viewport()->update();
    m_prepare.start();
    emit pageChanged();
}

void RevisionPages::turn(int by)
{
    const QList<int> shown = shownPages();
    if (shown.isEmpty())
        return;
    if (by > 0)
        setPage(shown.last() + 1);
    else if (shown.first() > 0)
        setPage(shown.first() - 1);
}

void RevisionPages::showPlace(int place)
{
    if (!m_book)
        return;
    const int p = m_book->pageOf(place);
    if (p < 0)
        return;
    setPage(p);
    const QList<QRectF> a = m_book->area(p, place, place + 1);
    if (!a.isEmpty() && verticalScrollBar()->maximum() > 0)
        verticalScrollBar()->setValue(int(a.first().top() * m_scale - viewport()->height() / 3.0));
    if (!a.isEmpty() && horizontalScrollBar()->maximum() > 0)
        horizontalScrollBar()->setValue(int(pageRect(p).left() + horizontalScrollBar()->value() + a.first().left() * m_scale - viewport()->width() / 2.0));
}

int RevisionPages::pageOfMark(const QString &id) const
{
    for (const OnPage &o : m_on)
        if (o.id == id)
            return o.first;
    return -1;
}

void RevisionPages::select(const QString &id)
{
    if (id == m_selected)
        return;
    m_selected = id;
    if (!m_showDone)
        refreshMarks(); // (a done one is shown only while it is selected)
    viewport()->update();
}

void RevisionPages::showMark(const QString &id)
{
    select(id);
    for (const OnPage &o : std::as_const(m_on))
        if (o.id == id) {
            showPlace(o.places.first().first);
            return;
        }
}

QRect RevisionPages::markRect(const QString &id) const
{
    QRectF r;
    for (const OnPage &o : m_on)
        if (o.id == id)
            for (int p : shownPages())
                for (const QRectF &a : o.areas.value(p))
                    r |= QRectF(toView(p, a.topLeft()), a.size() * m_scale);
    return r.toAlignedRect();
}

void RevisionPages::setShowDone(bool on)
{
    if (m_showDone == on)
        return;
    m_showDone = on;
    refreshMarks();
}

void RevisionPages::setZoom(double z)
{
    z = z <= 0 ? 0 : qBound(0.25, z, kLargest);
    if (qFuzzyCompare(z + 1, m_zoom + 1))
        return;
    // what is in the middle stays in the middle
    const QPointF middle(viewport()->width() / 2.0, viewport()->height() / 2.0);
    const int p = pageAt(middle);
    const QPointF mm = p < 0 ? QPointF() : toMm(p, middle);
    m_zoom = z;
    relayout();
    if (p >= 0 && m_zoom > 0) {
        const QPointF now = toView(p, mm);
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(now.x() - middle.x()));
        verticalScrollBar()->setValue(verticalScrollBar()->value() + int(now.y() - middle.y()));
    }
    emit zoomChanged();
}

void RevisionPages::zoomStep(bool larger) { setZoom(m_scale / kNatural * (larger ? 1.2 : 1 / 1.2)); }

// ---------------------------------------------------------------- painting

double RevisionPages::pagePixels() const
{
    if (!m_book)
        return 0;
    const QSizeF px = m_book->sheetMm() * m_scale * devicePixelRatioF();
    return px.width() * px.height();
}

double RevisionPages::keptPixels() const
{
    double n = 0;
    for (const QPixmap &pm : m_pixmaps)
        n += double(pm.width()) * pm.height();
    return n;
}

const QPixmap &RevisionPages::pixmapOf(int page)
{
    auto it = m_pixmaps.find(page);
    if (it != m_pixmaps.end())
        return *it;
    const QList<int> shown = shownPages();
    while (!m_pixmaps.isEmpty() && (m_pixmaps.size() >= kKept || keptPixels() + pagePixels() > kKeptPixels)) {
        int far = -1;
        for (auto i = m_pixmaps.cbegin(); i != m_pixmaps.cend(); ++i)
            if (far < 0 || qAbs(i.key() - m_page) > qAbs(far - m_page))
                far = i.key();
        m_pixmaps.remove(far);
    }
    const double dpr = devicePixelRatioF();
    const QSizeF px = m_book->sheetMm() * m_scale * dpr;
    QPixmap pm(qMax(1, qCeil(px.width())), qMax(1, qCeil(px.height())));
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        m_book->paint(&p, page, m_scale * dpr);
    }
    pm.setDevicePixelRatio(dpr);
    return *m_pixmaps.insert(page, pm);
}

void RevisionPages::prepareNext()
{
    if (!m_book || !isVisible() || m_doing != Doing::Nothing || pagePixels() > kMostPixels)
        return;
    // the page that is probably wanted next is there at once then
    const int next = shownPages().isEmpty() ? -1 : shownPages().last() + 1;
    for (int p : {next, next + 1})
        if (p > 0 && p < m_book->pageCount() && !m_pixmaps.contains(p) && (p == next || twoPages())) {
            pixmapOf(p);
            m_prepare.start();
            return;
        }
}

void RevisionPages::paintEvent(QPaintEvent *e)
{
    QPainter p(viewport());
    p.fillRect(e->rect(), theme::color(theme::Role::EditorPageSurround));
    if (!m_book)
        return;
    p.setRenderHint(QPainter::Antialiasing);
    for (int page : shownPages()) {
        const QRectF r = pageRect(page);
        if (!r.adjusted(-4, -4, 4, 4).intersects(e->rect()))
            continue;
        p.fillRect(r.translated(1.5, 2).adjusted(0, 0, 1, 1), QColor(0, 0, 0, 50));
        p.fillRect(r, paper());
        auto view = [&](const QRectF &mm) { return QRectF(r.topLeft() + mm.topLeft() * m_scale, mm.size() * m_scale); };
        // the marks lie under the letters
        for (const OnPage &o : std::as_const(m_on)) {
            const Mark *m = m_marks ? m_marks->mark(o.id) : nullptr;
            const QList<QRectF> areas = o.areas.value(page);
            if (!m || areas.isEmpty())
                continue;
            const QColor line = revision::kindLine(m->kind);
            for (const QRectF &a : areas) {
                const QRectF v = view(a).adjusted(-1, 0, 1, 1);
                if (!m->done)
                    p.fillRect(v, revision::kindColor(m->kind));
                p.setPen(QPen(m->done ? QColor(0x9a, 0x9a, 0x9a) : line, qMax(1.0, m_scale * 0.25), m->done ? Qt::DotLine : Qt::SolidLine));
                p.drawLine(v.bottomLeft(), v.bottomRight());
                if (m->kind == Kind::Cut && !m->done)
                    p.drawLine(QPointF(v.left(), v.center().y() + v.height() * 0.08), QPointF(v.right(), v.center().y() + v.height() * 0.08));
                if (o.id == m_selected) {
                    p.setPen(QPen(line.darker(120), 1.5));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(v.adjusted(-1.5, -1.5, 1.5, 1.5), 2, 2);
                }
            }
        }
        if (m_from >= 0 && m_to > m_from)
            for (const QRectF &a : m_book->area(page, m_from, m_to))
                p.fillRect(view(a).adjusted(-1, 0, 1, 1), revision::kindColor(m_kind).darker(106));
        if (m_pixmaps.contains(page) || (m_doing != Doing::Pinching && pagePixels() <= kMostPixels)) {
            p.drawPixmap(r.topLeft(), pixmapOf(page));
        } else { // (enlarged a lot, or two fingers are just changing its size: only what is to be seen, and no picture of it is kept)
            p.save();
            p.translate(r.topLeft());
            m_book->paint(&p, page, m_scale);
            p.restore();
        }
        // a sign in the margin: here is a note
        const double mm = m_book->sheetMm().width();
        const bool right = !twoPages() || !m_book->leftHand(page);
        QHash<int, int> used;
        for (const OnPage &o : std::as_const(m_on)) {
            const Mark *m = m_marks ? m_marks->mark(o.id) : nullptr;
            if (!m || o.first != page || o.areas.value(page).isEmpty())
                continue;
            const double d = qBound(9.0, m_scale * 3.2, 22.0);
            const double y = view(o.areas.value(page).first()).center().y();
            const int row = int(y / d);
            const double out = (used[row]++) * (d + 3);
            const QPointF c(right ? r.left() + (mm - 7) * m_scale - out : r.left() + 7 * m_scale + out, y);
            const QRectF sign(c.x() - d / 2, c.y() - d / 2, d, d);
            p.setPen(Qt::NoPen);
            p.setBrush(m->done ? QColor(0xb4, 0xb4, 0xb4) : revision::kindLine(m->kind));
            p.drawEllipse(sign);
            p.setPen(QPen(Qt::white, qMax(1.0, d / 11), Qt::SolidLine, Qt::RoundCap));
            if (m->done) {
                p.drawPolyline(QPolygonF{QPointF(c.x() - d * 0.2, c.y()), QPointF(c.x() - d * 0.05, c.y() + d * 0.17), QPointF(c.x() + d * 0.22, c.y() - d * 0.17)});
            } else if (!m->note.isEmpty() || !m->ink.isEmpty()) {
                for (double k : {-0.16, 0.0, 0.16})
                    p.drawLine(QPointF(c.x() - d * 0.2, c.y() + k * d), QPointF(c.x() + d * 0.2, c.y() + k * d));
            }
        }
    }
    if (m_stroke.size() > 1) {
        QPainterPath path(m_stroke.first());
        for (int i = 1; i < m_stroke.size(); ++i)
            path.lineTo(m_stroke[i]);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(revision::kindLine(m_kind), qMax(2.0, m_scale * 0.5), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
}

void RevisionPages::resizeEvent(QResizeEvent *e)
{
    QAbstractScrollArea::resizeEvent(e);
    relayout();
    emit pageChanged(); // (one page or two)
}

void RevisionPages::scrollContentsBy(int, int) { viewport()->update(); }

void RevisionPages::changeEvent(QEvent *e)
{
    QAbstractScrollArea::changeEvent(e);
    if (e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange)
        viewport()->update();
}

// ---------------------------------------------------------------- what a stroke of the pen means

QPair<int, int> RevisionPages::placesOfStroke(const PageBook &book, int page, const QVector<QPointF> &stroke)
{
    const QPair<int, int> none(-1, -1);
    if (stroke.isEmpty())
        return none;
    QRectF box(stroke.first(), QSizeF(0, 0));
    double length = 0;
    for (int i = 1; i < stroke.size(); ++i) {
        box.setLeft(qMin(box.left(), stroke[i].x()));
        box.setRight(qMax(box.right(), stroke[i].x()));
        box.setTop(qMin(box.top(), stroke[i].y()));
        box.setBottom(qMax(box.bottom(), stroke[i].y()));
        length += std::hypot(stroke[i].x() - stroke[i - 1].x(), stroke[i].y() - stroke[i - 1].y());
    }
    const QList<PageBook::Line> lines = book.lines(page);
    if (lines.isEmpty())
        return none;
    double height = 0, left = 1e9, right = 0;
    for (const PageBook::Line &l : lines) {
        height += l.box.height();
        left = qMin(left, l.box.left());
        right = qMax(right, l.box.right());
    }
    height /= lines.size();
    // The line that a height belongs to: a stroke under a line may touch the one below
    auto lineAt = [&](double y, double x) {
        int best = -1;
        double away = 0;
        for (int i = 0; i < lines.size(); ++i) {
            const QRectF &b = lines[i].box;
            const double top = b.top() + 0.22 * b.height(), bottom = b.bottom() + 0.42 * b.height();
            const double dy = y < top ? top - y : y > bottom ? y - bottom : 0;
            const double dx = x < b.left() ? b.left() - x : x > b.right() ? x - b.right() : 0;
            const double d = dy + dx * 0.05;
            if (dy <= height * 1.2 && (best < 0 || d < away)) {
                best = i;
                away = d;
            }
        }
        return best;
    };
    // The part of a line between two x values: words that the stroke covers by a third at least
    auto part = [&](int line, double x1, double x2) -> QPair<int, int> {
        const PageBook::Line &l = lines[line];
        if (x2 < l.box.left() || x1 > l.box.right())
            return {-1, -1};
        const int a = book.placeInLine(page, line, qMax(x1, l.box.left())), b = book.placeInLine(page, line, qMin(x2, l.box.right()));
        int from = -1, to = -1;
        for (int i = qMax(l.from, a - 40); i < l.to;) {
            const QPair<int, int> w = book.words(i, i);
            if (w.second <= w.first || w.second <= i) {
                ++i;
                continue;
            }
            if (w.first > b)
                break;
            const auto r = book.area(page, qMax(w.first, l.from), qMin(w.second, l.to));
            if (!r.isEmpty()) {
                const double over = qMin(x2, r.first().right()) - qMax(x1, r.first().left());
                if (over >= qMin(r.first().width() / 3, 4.0)) {
                    if (from < 0)
                        from = w.first;
                    to = w.second;
                }
            }
            i = w.second;
        }
        return {from, to};
    };

    const double w = box.width(), h = box.height();
    const double open = std::hypot(stroke.first().x() - stroke.last().x(), stroke.first().y() - stroke.last().y());
    // a ring around words
    if (w > 3 && h > height * 0.8 && open < length * 0.25 && length > 1.8 * (w + h) * 0.9) {
        QPolygonF ring(stroke);
        int from = -1, to = -1;
        for (int i = 0; i < lines.size(); ++i) {
            const PageBook::Line &l = lines[i];
            const double y = l.box.center().y();
            if (y < box.top() || y > box.bottom())
                continue;
            for (int k = l.from; k < l.to;) {
                const QPair<int, int> word = book.words(k, k);
                if (word.second <= k) {
                    ++k;
                    continue;
                }
                const auto r = book.area(page, qMax(word.first, l.from), qMin(word.second, l.to));
                if (!r.isEmpty() && ring.containsPoint(r.first().center(), Qt::OddEvenFill)) {
                    if (from < 0)
                        from = word.first;
                    to = word.second;
                }
                k = word.second;
            }
        }
        if (from >= 0)
            return {from, to};
    }
    // a line beside the text, or down through it: these lines as a whole
    if (h > height * 1.3 && h > 2.5 * w) {
        int from = -1, to = -1;
        for (const PageBook::Line &l : lines) {
            const double middle = l.box.center().y();
            if (middle < box.top() || middle > box.bottom())
                continue;
            from = from < 0 ? l.from : qMin(from, l.from);
            to = qMax(to, l.to);
        }
        return from < 0 ? none : book.words(from, to);
    }
    // from a word in one line to a word in another (as the mouse does)
    if (h > height * 1.3) {
        const int a = lineAt(stroke.first().y(), stroke.first().x()), b = lineAt(stroke.last().y(), stroke.last().x());
        if (a >= 0 && b >= 0 && a != b) {
            int p = book.placeInLine(page, a, stroke.first().x()), q = book.placeInLine(page, b, stroke.last().x());
            if (p > q)
                std::swap(p, q);
            return book.words(p, q);
        }
    }
    // along one line: under, through or over the words
    QVector<double> ys;
    for (const QPointF &s : stroke)
        ys << s.y();
    std::sort(ys.begin(), ys.end());
    const int line = lineAt(ys[ys.size() / 2], box.center().x());
    if (line < 0 || w < 1.5)
        return none;
    return part(line, box.left(), box.right());
}

// ---------------------------------------------------------------- input

QString RevisionPages::markAt(const QPointF &pos, Source src) const
{
    const int page = pageAt(pos);
    if (page < 0)
        return {};
    const double reach = src == Source::Finger ? 9 : src == Source::Pen ? 4 : 1;
    QString best;
    double size = 0;
    for (const OnPage &o : m_on) {
        double all = 0;
        bool hit = false;
        for (const QRectF &a : o.areas.value(page)) {
            const QRectF v = QRectF(toView(page, a.topLeft()), a.size() * m_scale);
            all += v.width() * v.height();
            hit = hit || v.adjusted(-reach, -reach, reach, reach).contains(pos);
        }
        // the sign in the margin
        if (!hit && o.first == page && !o.areas.value(page).isEmpty()) {
            const QRectF a = o.areas.value(page).first();
            const QRectF r = pageRect(page);
            const bool right = !twoPages() || !m_book->leftHand(page);
            const double x = right ? r.right() - 7 * m_scale : r.left() + 7 * m_scale;
            const double d = qBound(9.0, m_scale * 3.2, 22.0) / 2 + reach;
            const double y = toView(page, a.center()).y();
            hit = qAbs(pos.x() - x) <= d && qAbs(pos.y() - y) <= d;
        }
        if (hit && (best.isEmpty() || all < size)) { // (one inside another: the smaller one)
            best = o.id;
            size = all;
        }
    }
    return best;
}

void RevisionPages::setRange(int from, int to)
{
    if (from == m_from && to == m_to)
        return;
    m_from = from;
    m_to = to;
    viewport()->update();
}

void RevisionPages::pointerDown(Source src, const QPointF &pos, bool eraser)
{
    if (!m_book)
        return;
    m_source = src;
    m_down = m_last = pos;
    m_downAt = PenInput::instance().now();
    m_anchor = -1;
    m_stroke.clear();
    m_erasing.clear();
    if (src == Source::Pen) {
        m_doing = eraser ? Doing::Erasing : Doing::Drawing;
        m_strokePage = pageAt(pos);
        if (!eraser)
            m_stroke << pos;
        else if (const QString id = markAt(pos, src); !id.isEmpty())
            m_erasing << id;
        return;
    }
    m_doing = Doing::Undecided;
    if (src == Source::Mouse || m_fingerMarks)
        m_anchor = placeAt(pos);
}

void RevisionPages::pointerMove(Source src, const QPointF &pos)
{
    if (!m_book || m_doing == Doing::Nothing || src != m_source)
        return;
    const QPointF by = pos - m_last;
    switch (m_doing) {
    case Doing::Drawing: {
        if (std::hypot(by.x(), by.y()) < 1)
            return;
        const double w = qMax(2.0, m_scale * 0.5) + 2;
        viewport()->update(QRectF(m_last, pos).normalized().adjusted(-w, -w, w, w).toAlignedRect());
        m_stroke << pos;
        break;
    }
    case Doing::Erasing:
        if (const QString id = markAt(pos, src); !id.isEmpty() && !m_erasing.contains(id))
            m_erasing << id;
        break;
    case Doing::Undecided:
        if (std::hypot(pos.x() - m_down.x(), pos.y() - m_down.y()) < (src == Source::Mouse ? 4 : kTapPx))
            return; // (m_last stays: the way so far counts)
        if (src == Source::Finger && !m_fingerMarks)
            m_doing = Doing::Moving;
        else if (m_anchor >= 0)
            m_doing = Doing::Marking;
        else {
            m_doing = src == Source::Finger ? Doing::Moving : Doing::Nothing;
            break;
        }
        m_last = m_down;
        pointerMove(src, pos);
        return;
    case Doing::Marking: {
        const int at = placeAt(pos, 1000);
        if (at >= 0) {
            const auto r = m_book->words(qMin(m_anchor, at), qMax(m_anchor, at));
            setRange(r.first, r.second);
        }
        // waiting below the last line brings the next page
        const int last = shownPages().last();
        const QRectF r = pageRect(last);
        const auto lines = m_book->lines(last);
        const bool below = pageAt(pos) == last && !lines.isEmpty() && pos.y() > toView(last, lines.last().box.bottomLeft()).y() + 6 && pos.x() > r.left();
        if (!below)
            m_edge.stop();
        else if (!m_edge.isActive())
            m_edge.start();
        break;
    }
    case Doing::Moving: {
        const bool wide = horizontalScrollBar()->maximum() > 0, tall = verticalScrollBar()->maximum() > 0;
        if (tall)
            verticalScrollBar()->setValue(verticalScrollBar()->value() - int(by.y()));
        const int x = horizontalScrollBar()->value();
        if (wide)
            horizontalScrollBar()->setValue(x - int(by.x()));
        // at the edge (or when nothing can be scrolled) the page itself follows the finger
        if (!wide || horizontalScrollBar()->value() == x || m_swipe != 0) {
            m_swipe += by.x();
            viewport()->update();
        }
        break;
    }
    default: break;
    }
    m_last = pos;
}

void RevisionPages::pointerUp(Source src, const QPointF &pos)
{
    if (!m_book || m_doing == Doing::Nothing || src != m_source) {
        m_doing = Doing::Nothing;
        return;
    }
    const Doing doing = m_doing;
    m_edge.stop();
    m_doing = Doing::Nothing;
    const bool tap = std::hypot(pos.x() - m_down.x(), pos.y() - m_down.y()) < (src == Source::Mouse ? 4 : kTapPx);
    switch (doing) {
    case Doing::Drawing: {
        QVector<QPointF> mm;
        double longest = 0;
        for (const QPointF &s : std::as_const(m_stroke)) {
            mm << toMm(m_strokePage, s);
            longest = qMax(longest, std::hypot(s.x() - m_down.x(), s.y() - m_down.y()));
        }
        m_stroke.clear();
        viewport()->update();
        if (longest < kTapPx) {
            const QString id = markAt(pos, src);
            if (id.isEmpty())
                emit nothingHit();
            else
                emit markOpened(id, src);
            break;
        }
        const auto r = m_strokePage < 0 ? QPair<int, int>(-1, -1) : placesOfStroke(*m_book, m_strokePage, mm);
        if (r.first >= 0 && r.second > r.first)
            emit marked(r.first, r.second, src);
        break;
    }
    case Doing::Erasing:
        if (!m_erasing.isEmpty())
            emit erased(m_erasing);
        break;
    case Doing::Undecided: {
        if (!tap)
            break;
        const QString id = markAt(pos, src);
        if (!id.isEmpty()) {
            emit markOpened(id, src);
            break;
        }
        emit nothingHit();
        // a tap beside the text turns the page, as on an e-book reader
        if (src == Source::Finger && PenInput::instance().now() - m_downAt < 400) {
            const double x = pos.x() / qMax(1, viewport()->width());
            if (x < 0.12)
                turn(-1);
            else if (x > 0.88)
                turn(1);
        }
        break;
    }
    case Doing::Marking: {
        const int a = m_from, b = m_to;
        setRange(-1, -1);
        if (a >= 0 && b > a)
            emit marked(a, b, src);
        break;
    }
    case Doing::Moving: {
        const QPointF way = pos - m_down;
        const double swipe = m_swipe;
        m_swipe = 0;
        viewport()->update();
        const bool tall = verticalScrollBar()->maximum() > 0;
        if (qAbs(swipe) > 50 && qAbs(way.x()) > 1.3 * qAbs(way.y()))
            turn(swipe < 0 ? 1 : -1);
        else if (!tall && qAbs(way.y()) > 70 && qAbs(way.y()) > 1.5 * qAbs(way.x()))
            turn(way.y() < 0 ? 1 : -1);
        break;
    }
    default: break;
    }
    m_anchor = -1;
}

void RevisionPages::pointerCancel()
{
    m_edge.stop();
    m_doing = Doing::Nothing;
    m_anchor = -1;
    m_stroke.clear();
    m_erasing.clear();
    m_swipe = 0;
    setRange(-1, -1);
    viewport()->update();
}

bool RevisionPages::viewportEvent(QEvent *e)
{
    switch (e->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        return touch(static_cast<QTouchEvent *>(e));
    case QEvent::TabletPress:
    case QEvent::TabletMove:
    case QEvent::TabletRelease:
        tablet(static_cast<QTabletEvent *>(e));
        return true;
    default: break;
    }
    return QAbstractScrollArea::viewportEvent(e);
}

void RevisionPages::tablet(QTabletEvent *e)
{
    PenInput::instance().feedTablet(e);
    const QPointF pos = e->position();
    const bool eraser = e->pointerType() == QPointingDevice::PointerType::Eraser || (e->buttons() & (Qt::RightButton | Qt::MiddleButton));
    if (e->type() == QEvent::TabletPress) {
        setFocus();
        pointerCancel(); // (a hand that touched first)
        pointerDown(Source::Pen, pos, eraser);
    } else if (e->type() == QEvent::TabletMove) {
        pointerMove(Source::Pen, pos);
    } else {
        pointerUp(Source::Pen, pos);
    }
    e->accept();
}

bool RevisionPages::touch(QTouchEvent *e)
{
    e->accept();
    if (e->type() == QEvent::TouchCancel) {
        if (m_source == Source::Finger)
            pointerCancel();
        return true;
    }
    // the hand that holds the pen
    if (PenInput::instance().inUse(1000)) {
        if (m_source == Source::Finger && m_doing != Doing::Nothing)
            pointerCancel();
        return true;
    }
    QList<QPointF> at;
    for (const QEventPoint &pt : e->points())
        if (pt.state() != QEventPoint::Released)
            at << pt.position();
    if (at.size() >= 2) {
        const QPointF middle = (at[0] + at[1]) / 2;
        const double apart = std::hypot(at[0].x() - at[1].x(), at[0].y() - at[1].y());
        if (m_doing != Doing::Pinching) {
            pointerCancel();
            m_source = Source::Finger;
            m_doing = Doing::Pinching;
            m_pinchStart = qMax(20.0, apart);
            m_pinchScale = m_scale / kNatural;
            m_down = m_pinchAt = middle;
            return true;
        }
        const double times = apart / m_pinchStart;
        if (qAbs(times - 1) > 0.12 || m_zoom != 0) {
            const double want = m_pinchScale * times;
            const int p = pageAt(middle);
            const QPointF mm = toMm(p, m_pinchAt);
            if (qAbs(want * kNatural / m_scale - 1) > 0.03) {
                setZoom(want);
                const QPointF now = toView(p, mm);
                horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(now.x() - middle.x()));
                verticalScrollBar()->setValue(verticalScrollBar()->value() + int(now.y() - middle.y()));
            } else {
                horizontalScrollBar()->setValue(horizontalScrollBar()->value() - int(middle.x() - m_pinchAt.x()));
                verticalScrollBar()->setValue(verticalScrollBar()->value() - int(middle.y() - m_pinchAt.y()));
            }
        }
        m_pinchAt = middle;
        return true;
    }
    if (m_doing == Doing::Pinching) {
        if (at.isEmpty()) {
            m_doing = Doing::Nothing;
            m_prepare.start();
            const QPointF way = m_pinchAt - m_down;
            // two fingers moved together turn the page (also with "Finger Marks"); a zoom near the whole page is the whole page
            if (m_zoom == 0 && qAbs(way.x()) > 50 && qAbs(way.x()) > 1.3 * qAbs(way.y()))
                turn(way.x() < 0 ? 1 : -1);
            else if (m_zoom > 0) {
                const QSizeF mm = m_book ? m_book->sheetMm() : QSizeF(150, 220);
                const double whole = qMin((viewport()->width() - 2 * kEdge) / mm.width(), (viewport()->height() - 2 * kEdge) / mm.height());
                if (m_scale < whole * 1.06)
                    setZoom(0);
            }
        }
        return true; // (one finger left: nothing until it is up too)
    }
    const QEventPoint &pt = e->points().first();
    switch (pt.state()) {
    case QEventPoint::Pressed: pointerDown(Source::Finger, pt.position()); break;
    case QEventPoint::Released: pointerUp(Source::Finger, pt.position()); break;
    default: pointerMove(Source::Finger, pt.position()); break;
    }
    return true;
}

void RevisionPages::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || e->source() != Qt::MouseEventNotSynthesized)
        return; // (a mouse event that the system makes of a touch or the pen: it was seen already)
    pointerDown(Source::Mouse, e->position());
}

void RevisionPages::mouseMoveEvent(QMouseEvent *e)
{
    if (e->source() != Qt::MouseEventNotSynthesized)
        return;
    if (e->buttons() & Qt::LeftButton) {
        pointerMove(Source::Mouse, e->position());
        return;
    }
    viewport()->setCursor(!markAt(e->position(), Source::Mouse).isEmpty() ? Qt::PointingHandCursor : placeAt(e->position(), 1) >= 0 ? Qt::IBeamCursor : Qt::ArrowCursor);
}

void RevisionPages::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && e->source() == Qt::MouseEventNotSynthesized)
        pointerUp(Source::Mouse, e->position());
}

void RevisionPages::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || e->source() != Qt::MouseEventNotSynthesized || !m_book)
        return;
    m_doing = Doing::Nothing;
    if (!markAt(e->position(), Source::Mouse).isEmpty())
        return; // (its first click has opened it)
    const int at = placeAt(e->position(), 2);
    if (at < 0)
        return;
    const auto r = m_book->words(at, at);
    if (r.second > r.first)
        emit marked(r.first, r.second, Source::Mouse);
}

void RevisionPages::wheelEvent(QWheelEvent *e)
{
    const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
    if (e->modifiers() & Qt::ControlModifier) {
        if (d)
            zoomStep(d > 0);
        e->accept();
        return;
    }
    QScrollBar *v = verticalScrollBar();
    const bool end = d < 0 ? v->value() >= v->maximum() : v->value() <= 0;
    if (!end) {
        QAbstractScrollArea::wheelEvent(e);
        return;
    }
    // one notch of the wheel, one turn of the page (a touch pad sends many small steps)
    static constexpr int kNotch = 120;
    m_swipe = 0;
    const int before = property("qbWheel").toInt();
    int sum = (before > 0) == (d > 0) ? before + d : d;
    if (qAbs(sum) >= kNotch) {
        turn(sum < 0 ? 1 : -1);
        sum = 0;
    }
    setProperty("qbWheel", sum);
    e->accept();
}

void RevisionPages::keyPressEvent(QKeyEvent *e)
{
    QScrollBar *v = verticalScrollBar();
    switch (e->key()) {
    case Qt::Key_Right:
    case Qt::Key_PageDown: turn(1); return;
    case Qt::Key_Left:
    case Qt::Key_PageUp: turn(-1); return;
    case Qt::Key_Space:
    case Qt::Key_Down: {
        const bool back = e->key() == Qt::Key_Space && (e->modifiers() & Qt::ShiftModifier);
        if (back ? v->value() <= 0 : v->value() >= v->maximum())
            turn(back ? -1 : 1);
        else
            v->setValue(v->value() + (e->key() == Qt::Key_Space ? (back ? -1 : 1) * v->pageStep() * 9 / 10 : 60));
        return;
    }
    case Qt::Key_Up:
        if (v->value() <= 0)
            turn(-1);
        else
            v->setValue(v->value() - 60);
        return;
    case Qt::Key_Home: setPage(0); return;
    case Qt::Key_End: setPage(m_book ? m_book->pageCount() - 1 : 0); return;
    default: break;
    }
    e->ignore();
}

} // namespace qb
