// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Writing tool "Story Arc Analyzer" (0.108.0, items 360 and 361): the graph of the tension along the Draft, with the folders
// as bands above it. Its colors come from the program's theme (the palette): the tension in the theme's highlight color, the
// other curves and the bands in hues turned from it.
//
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder (see Analysis.h).
#include "ArcData.h"

#include <QFontMetricsF>
#include <QImage>
#include <algorithm>
#include <QWidget>

#include <array>

namespace storyarc {

// One normalized edge per document, plus the right edge of the last one.
// Keep the final number visible even when the last documents are very short.
inline QList<QPair<int, QRectF>> numberLabels(const QList<double> &edges, const QRectF &area, const QFontMetricsF &metrics)
{
    QList<QPair<int, QRectF>> labels;
    const int last = int(edges.size()) - 2;
    if (last < 0)
        return labels;
    auto bounds = [&](int i) {
        const double w = metrics.horizontalAdvance(QString::number(i + 1)) + 2;
        const double center = area.left() + area.width() * (edges[i] + edges[i + 1]) / 2;
        const double x = std::clamp(center - w / 2, area.left(), std::max(area.left(), area.right() - w));
        return QRectF(x, area.bottom() + 2, w, metrics.height());
    };
    const QRectF end = bounds(last);
    double right = area.left() - 8;
    for (int i = 0; i <= last; ++i) {
        const QRectF label = bounds(i);
        if (i != last && (label.left() < right + 8 || label.right() + 8 > end.left()))
            continue;
        labels.append(qMakePair(i + 1, label));
        right = label.right();
    }
    return labels;
}

struct Band {
    QString title, id;
    int first = 0, last = 0, depth = 0;
    int hue = 0;   // which of the band colors
};

class ArcPlot : public QWidget
{
    Q_OBJECT
public:
    explicit ArcPlot(QWidget *parent = nullptr);

    QList<Doc> docs;
    QList<Band> bands;
    int reference = -1;
    int selected = -1;
    int zoom = 0; // quarter octaves above fit-to-width
    bool wordAxis = false;
    std::array<bool, 4> extra{};   // emotion, action, explanation, dialogue

    void resetSize();
    QSize sizeHint() const override;
    int hit(const QPointF &p) const;
    // the graph as a picture, at most `maxWidth` x `maxHeight` pixels (a long Draft at a high zoom is scaled down)
    QImage image(int maxWidth = 6000, int maxHeight = 2400) const;

    // the colors of the curves (index 0: the tension; 1 to 4: the extra curves) and of the bands, from `palette`
    static QColor curveColor(const QPalette &palette, int index);
    static QColor bandColor(const QPalette &palette, int index);
    static constexpr int kExtraFeatures[4] = {Emotion, Action, Explanation, Dialogue};

signals:
    void chosen(int index);
    void opened(int index);
    void zoomBy(int steps, int plotX);
    void panBy(int pixels);

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    QPoint m_press, m_last;
    int m_wheel = 0;
    bool m_pressed = false, m_dragging = false;
    void paint(QPainter &p, const QRect &r) const;
    QRectF area(const QRect &r) const;
    QList<double> edges() const;
    int bandDepth() const;
};

// the role's and the value's names in the program's language
QString roleName(int role);
QString featureName(int feature);

} // namespace storyarc
