// SPDX-License-Identifier: GPL-3.0-or-later
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder 0.108.0 (see Analysis.h).
#include "ArcPlot.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace storyarc {

namespace {
const char *const kRoles[] = {
    QT_TRANSLATE_NOOP("storyarc::Names", "Introduction"),   QT_TRANSLATE_NOOP("storyarc::Names", "Exposition / Worldbuilding"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Character development"), QT_TRANSLATE_NOOP("storyarc::Names", "Build-up"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Conflict"),       QT_TRANSLATE_NOOP("storyarc::Names", "Turning point"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Climax"),         QT_TRANSLATE_NOOP("storyarc::Names", "Resolution"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Denouement"),     QT_TRANSLATE_NOOP("storyarc::Names", "Transition"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Reflection"),     QT_TRANSLATE_NOOP("storyarc::Names", "Uncertain")};
const char *const kFeatures[] = {
    QT_TRANSLATE_NOOP("storyarc::Names", "Conflict"),    QT_TRANSLATE_NOOP("storyarc::Names", "Suspense"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Action"),      QT_TRANSLATE_NOOP("storyarc::Names", "Emotion"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Explanation"), QT_TRANSLATE_NOOP("storyarc::Names", "Reflection"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Resolution"),  QT_TRANSLATE_NOOP("storyarc::Names", "Description"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Pace"),        QT_TRANSLATE_NOOP("storyarc::Names", "Dialogue"),
    QT_TRANSLATE_NOOP("storyarc::Names", "Surprise"),    QT_TRANSLATE_NOOP("storyarc::Names", "Introduction")};
} // namespace

QString roleName(int role) { return QCoreApplication::translate("storyarc::Names", kRoles[std::clamp(role, 0, int(Unknown))]); }
QString featureName(int feature)
{
    return QCoreApplication::translate("storyarc::Names", kFeatures[std::clamp(feature, 0, int(FeatureCount) - 1)]);
}

// 0.108.0 (item 361): the colors follow the theme. The tension is the highlight color; the others are its hue turned by a fifth
// of the circle each, as bright as the text needs on this background
QColor ArcPlot::curveColor(const QPalette &palette, int index)
{
    const QColor hl = palette.color(QPalette::Highlight);
    if (index == 0)
        return hl;
    const bool dark = palette.color(QPalette::Base).lightness() < 128;
    const int hue = ((hl.hslHue() < 0 ? 210 : hl.hslHue()) + index * 72) % 360;
    return QColor::fromHsl(hue, 150, dark ? 170 : 95);
}

QColor ArcPlot::bandColor(const QPalette &palette, int index)
{
    const QColor hl = palette.color(QPalette::Highlight);
    const bool dark = palette.color(QPalette::Base).lightness() < 128;
    const int hue = ((hl.hslHue() < 0 ? 210 : hl.hslHue()) + index * 53) % 360;
    return QColor::fromHsl(hue, 110, dark ? 150 : 120);
}

ArcPlot::ArcPlot(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("storyArcPlot"));
    setMouseTracking(true);
    setMinimumHeight(265);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

int ArcPlot::bandDepth() const
{
    int depth = 0;
    for (const Band &b : bands)
        depth = std::max(depth, b.depth + 1);
    return std::min(depth, 12);
}

void ArcPlot::resetSize()
{
    // 0.109.1 (item 409): as wide as the view times the zoom (before: 28 pixels a document times the zoom, so a long Draft never
    // fitted the window: 150 documents showed about 40 at the lowest zoom); at 1 the scroll area makes it as wide as the view
    setMinimumWidth(zoom > 1.0001 && viewWidth > 0 ? int(std::lround(viewWidth * zoom)) : 0);
    setMinimumHeight(225 + bandDepth() * 17);
    update();
}

QSize ArcPlot::sizeHint() const { return QSize(760, minimumHeight()); }

QRectF ArcPlot::area(const QRect &r) const
{
    const int depth = bandDepth();
    return QRectF(r.left() + 46, r.top() + 12 + 17 * depth, std::max(1, r.width() - 62), std::max(1, r.height() - 45 - 17 * depth));
}

QList<double> ArcPlot::edges() const
{
    QList<double> e{0};
    double sum = 0;
    for (const Doc &d : docs) {
        sum += wordAxis ? std::max(1, d.words) : 1;
        e << sum;
    }
    if (sum > 0)
        for (double &x : e)
            x /= sum;
    return e;
}

double ArcPlot::centerOf(int i) const
{
    const QRectF a = area(rect());
    const QList<double> e = edges();
    if (i < 0 || i + 1 >= e.size())
        return a.left();
    return a.left() + a.width() * (e[i] + e[i + 1]) / 2;
}

QList<int> ArcPlot::numbered(const QRect &r) const
{
    QList<int> out;
    if (docs.isEmpty())
        return out;
    const QRectF a = area(r);
    const QList<double> e = edges();
    const QFontMetricsF fm(font());
    const double gap = 8;
    const double widest = fm.horizontalAdvance(QString::number(docs.size())) + gap;
    // the smallest round step at which the numbers have room on average
    const double perDoc = a.width() / double(docs.size());
    int step = 1;
    for (int k = 1; k <= 1000000; k *= 10) {
        int found = 0;
        for (int m : {1, 2, 5})
            if (perDoc * m * k >= widest) {
                found = m * k;
                break;
            }
        if (found) {
            step = found;
            break;
        }
    }
    double lastRight = -1e18;
    for (int i = 0; i < docs.size(); ++i) {
        if (i != 0 && (i + 1) % step != 0)
            continue;
        const double x = a.left() + a.width() * (e[i] + e[i + 1]) / 2;
        const double half = fm.horizontalAdvance(QString::number(i + 1)) / 2;
        if (x - half < lastRight + gap)   // (by words the documents are not equally wide: no number on top of another)
            continue;
        out << i;
        lastRight = x + half;
    }
    return out;
}

int ArcPlot::hit(const QPointF &p) const
{
    const QRectF a = area(rect());
    if (docs.isEmpty() || !a.adjusted(0, -3, 0, 3).contains(p))
        return -1;
    const QList<double> e = edges();
    const double x = (p.x() - a.left()) / a.width();
    const auto it = std::upper_bound(e.begin(), e.end(), x);
    return std::clamp(int(it - e.begin()) - 1, 0, int(docs.size()) - 1);
}

void ArcPlot::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    paint(p, rect());
}

QImage ArcPlot::image(int maxWidth, int maxHeight) const
{
    // 0.108.0 (item 361): the export is drawn at most this large (the preview grabbed the widget, which at zoom 8 and a long
    // Draft is a picture of hundreds of megabytes)
    QSize size = this->size().expandedTo(minimumSize());
    size.setWidth(std::max(1, size.width()));
    size.setHeight(std::max(1, size.height()));
    const double scale = std::min({1.0, double(maxWidth) / size.width(), double(maxHeight) / size.height()});
    QImage img(QSize(std::max(1, int(size.width() * scale)), std::max(1, int(size.height() * scale))), QImage::Format_ARGB32);
    img.fill(palette().color(QPalette::Base));
    QPainter p(&img);
    p.scale(scale, scale);
    paint(p, QRect(QPoint(0, 0), size));
    return img;
}

void ArcPlot::paint(QPainter &p, const QRect &r) const
{
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(r, palette().base());
    const QRectF a = area(r);
    const QList<double> e = edges();
    auto xy = [&](int i, double value) {
        return QPointF(a.left() + a.width() * (e[i] + e[i + 1]) / 2, a.bottom() - a.height() * value / 100);
    };
    const QColor fg = palette().color(QPalette::Text);
    if (docs.isEmpty()) {
        p.setPen(fg);
        p.drawText(r, Qt::AlignCenter, tr("The Draft has no text yet."));
        return;
    }
    for (const Band &b : bands) {
        if (b.first < 0 || b.last >= docs.size() || b.first > b.last)
            continue;
        const double x = a.left() + e[b.first] * a.width(), w = (e[b.last + 1] - e[b.first]) * a.width();
        QColor bg = bandColor(palette(), b.hue);
        bg.setAlpha(b.depth == 0 ? 25 : 10);
        p.fillRect(QRectF(x, a.top(), w, a.height()), bg);
        if (b.depth < 12) {
            bg.setAlpha(70);
            const QRectF br(x, r.top() + 5 + b.depth * 17, w - 1, 15);
            p.fillRect(br, bg);
            p.setPen(fg);
            p.drawText(br.adjusted(3, 0, -3, 0), Qt::AlignCenter,
                       p.fontMetrics().elidedText(b.title, Qt::ElideRight, std::max(0, int(w) - 6)));
        }
    }
    for (int v = 0; v <= 100; v += 25) {
        const double y = a.bottom() - a.height() * v / 100;
        QColor grid = fg;
        grid.setAlpha(35);
        p.setPen(grid);
        p.drawLine(QPointF(a.left(), y), QPointF(a.right(), y));
        p.setPen(fg);
        p.drawText(QRectF(r.left(), y - 9, 40, 18), Qt::AlignRight | Qt::AlignVCenter, QString::number(v));
    }
    if (reference >= 0 && reference < int(references().size())) {
        QPainterPath path;
        const Reference &ref = references()[reference];
        for (size_t j = 0; j < ref.points.size(); ++j) {
            const QPointF pt(a.left() + a.width() * ref.points[j].first, a.bottom() - a.height() * ref.points[j].second / 100);
            if (j)
                path.lineTo(pt);
            else
                path.moveTo(pt);
        }
        p.setPen(QPen(fg, 1.8, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    if (selected >= 0 && selected < docs.size()) {
        QColor col = palette().color(QPalette::Highlight);
        col.setAlpha(55);
        p.fillRect(QRectF(a.left() + e[selected] * a.width(), a.top(), (e[selected + 1] - e[selected]) * a.width(), a.height()), col);
    }
    auto draw = [&](const QColor &c, int feature) {
        QPainterPath path;
        bool start = true;
        for (int i = 0; i < docs.size(); ++i) {
            if (!valid(docs[i])) {
                start = true;
                continue;
            }
            const double v = feature < 0 ? effectiveStrength(docs[i]) : docs[i].a.f[feature];
            const QPointF pt = xy(i, v);
            if (start)
                path.moveTo(pt);
            else
                path.lineTo(pt);
            start = false;
        }
        p.setPen(QPen(c, feature < 0 ? 2.7 : 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        for (int i = 0; i < docs.size(); ++i)
            if (valid(docs[i])) {
                p.setBrush(c);
                const int rad = i == selected ? 5 : 3;
                p.drawEllipse(xy(i, feature < 0 ? effectiveStrength(docs[i]) : docs[i].a.f[feature]), rad, rad);
            }
    };
    for (int i = 0; i < 4; ++i)
        if (extra[i])
            draw(curveColor(palette(), i + 1), kExtraFeatures[i]);
    draw(curveColor(palette(), 0), -1);
    p.setPen(fg);
    for (int i : numbered(r))   // 0.109.1 (item 409): thinned out so that they stay readable
        p.drawText(QRectF(xy(i, 0).x() - 30, a.bottom() + 3, 60, 15), Qt::AlignCenter, QString::number(i + 1));
    p.drawText(QRectF(a.left(), r.bottom() - 19, a.width(), 18), Qt::AlignCenter,
               wordAxis ? tr("Position in the manuscript by words") : tr("Order of the documents"));
}

void ArcPlot::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pressed && (e->buttons() & Qt::LeftButton)) {
        const QPointF g = e->globalPosition();
        if (!m_dragging && (e->position() - m_pressAt).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragging = true;
            QToolTip::hideText();
            setCursor(Qt::ClosedHandCursor);
        }
        if (m_dragging) {
            const double dx = g.x() - m_lastDrag.x();
            m_lastDrag = g;
            if (dx != 0)
                emit dragged(dx);
            return;
        }
    }
    const int i = hit(e->position());
    if (i < 0) {
        QToolTip::hideText();
        return;
    }
    const Doc &d = docs[i];
    const QString value = valid(d) ? QStringLiteral("%1/100").arg(effectiveStrength(d)) : QStringLiteral("\u2013");
    const QString t = QStringLiteral("%1\n%2\n%3 \u00b7 %4\n%5")
                          .arg(d.title, d.path, roleName(effectiveRole(d)), value, tr("Words: %1").arg(d.words));
    QToolTip::showText(e->globalPosition().toPoint(), t.toHtmlEscaped().replace(QStringLiteral("\n"), QStringLiteral("<br>")), this);
}

// 0.109.1 (item 409): a click (press and release without a move) chooses the document; with the button held the graph is dragged
// left and right. The places are taken on the screen: the graph itself moves under the mouse while it is dragged.
void ArcPlot::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_pressed = true;
    m_dragging = false;
    m_pressAt = e->position();
    m_lastDrag = e->globalPosition();
}

void ArcPlot::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_pressed)
        return;
    const bool was = m_dragging;
    m_pressed = m_dragging = false;
    if (zoom > 1.0001)
        setCursor(Qt::OpenHandCursor);
    else
        unsetCursor();
    if (!was) {
        const int i = hit(m_pressAt);
        if (i >= 0)
            emit chosen(i);
    }
}

void ArcPlot::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int i = hit(e->position());
    if (i >= 0 && e->button() == Qt::LeftButton)
        emit opened(i);
}

void ArcPlot::wheelEvent(QWheelEvent *e)
{
    // the wheel zooms; a sideways wheel (or a touchpad moved sideways) scrolls as the scroll area does it
    const QPoint d = e->angleDelta();
    if (d.y() == 0 || std::abs(d.x()) > std::abs(d.y()) || (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        e->ignore();
        return;
    }
    emit wheelZoom(d.y(), e->position().x());
    e->accept();
}

} // namespace storyarc
