#pragma once
// 0.116.0 (the revision pass): the finished pages on the screen, with the marks on them. One page or an open book of two, as the window
// has room for. Marking:
//   - the mouse drags over a passage; a double click takes a word;
//   - the pen draws: a line under, through or over words, a line beside some lines, or a ring around words marks them; the eraser end
//     takes marks away;
//   - the finger turns and moves the pages and zooms with two fingers; with "Finger Marks" one finger marks like the mouse, and two
//     fingers turn the pages;
//   - a click or tap on a mark opens it.
// The pages are only shown here; what becomes of a marked passage is the window's business (RevisionWindow).
#include "compile/PageBook.h"
#include "core/RevisionMarks.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QVector>

#include <memory>

class QTabletEvent;
class QTouchEvent;

namespace qb {

class RevisionPages : public QAbstractScrollArea
{
    Q_OBJECT
public:
    enum class Source { Mouse, Pen, Finger };
    explicit RevisionPages(QWidget *parent = nullptr);

    void setBook(std::shared_ptr<compile::PageBook> book); // stays at the page it shows
    compile::PageBook *book() const { return m_book.get(); }
    void setMarks(revision::Marks *marks);
    void refreshMarks(); // the marks' places on the pages are found again

    int page() const { return m_page; }
    QList<int> shownPages() const; // one or two
    bool twoPages() const { return shownPages().size() > 1; }
    void setPage(int page);
    void turn(int pages); // +1, -1: to the next, the previous page or pair
    void showPlace(int place);
    // where a mark is on the pages (the first page; -1: it is not on them)
    int pageOfMark(const QString &id) const;
    void showMark(const QString &id); // turns to its page and selects it
    void select(const QString &id);
    QString selected() const { return m_selected; }
    QRect markRect(const QString &id) const; // in the viewport; empty when it is not on a page shown now

    void setKind(revision::Kind k) { m_kind = k; }
    void setFingerMarks(bool on) { m_fingerMarks = on; }
    void setShowDone(bool on);

    // Zoom: 0 = the whole page, else times the natural size
    double zoom() const { return m_zoom; }
    void setZoom(double z);
    void zoomStep(bool larger);
    double scale() const { return m_scale; } // pixels for a millimeter
    double keptPixels() const;               // of the pages that are kept as pictures (4 bytes each)
    QRectF pageRect(int page) const;         // in the viewport (empty: not shown)
    QPointF toView(int page, const QPointF &mm) const;

    // The places that a stroke of the pen on a page means (millimeters); (-1, -1): none
    static QPair<int, int> placesOfStroke(const compile::PageBook &book, int page, const QVector<QPointF> &stroke);

    // ---- the input (public: also for Android's own code and the checks)
    void pointerDown(Source src, const QPointF &pos, bool eraser = false);
    void pointerMove(Source src, const QPointF &pos);
    void pointerUp(Source src, const QPointF &pos);
    void pointerCancel();

signals:
    void pageChanged();
    void zoomChanged();
    void marked(int from, int to, qb::RevisionPages::Source source); // whole words
    void markOpened(const QString &id, qb::RevisionPages::Source source);
    void nothingHit();                                               // a click or tap beside every mark
    void erased(const QStringList &ids);

protected:
    bool viewportEvent(QEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    struct OnPage {
        QString id;
        QList<QPair<int, int>> places;
        QHash<int, QList<QRectF>> areas; // page -> millimeters
        int first = -1;                  // its first page
    };
    void relayout();
    QSizeF spreadMm() const;
    int pageAt(const QPointF &pos) const;
    QPointF toMm(int page, const QPointF &pos) const;
    int placeAt(const QPointF &pos, double reachMm = 6) const;
    QString markAt(const QPointF &pos, Source src) const;
    double pagePixels() const; // of a page as it is shown now
    const QPixmap &pixmapOf(int page);
    void prepareNext();
    bool touch(QTouchEvent *e);
    void tablet(QTabletEvent *e);
    void setRange(int from, int to);
    bool isShown(const revision::Mark &m) const;

    std::shared_ptr<compile::PageBook> m_book;
    QPointer<revision::Marks> m_marks;
    QList<OnPage> m_on;
    QString m_selected;
    int m_page = 0;
    double m_zoom = 0, m_scale = 2;
    revision::Kind m_kind = revision::Kind::Mark;
    bool m_fingerMarks = false, m_showDone = true;
    QHash<int, QPixmap> m_pixmaps;
    QTimer m_prepare;

    // what a pointer is doing
    enum class Doing { Nothing, Undecided, Marking, Drawing, Erasing, Moving, Pinching };
    Doing m_doing = Doing::Nothing;
    Source m_source = Source::Mouse;
    QPointF m_down, m_last;
    qint64 m_downAt = 0;
    int m_anchor = -1;
    int m_from = -1, m_to = -1;        // the passage being marked
    int m_strokePage = -1;
    QVector<QPointF> m_stroke;         // in the viewport
    QStringList m_erasing;
    double m_pinchStart = 0, m_pinchScale = 1;
    QPointF m_pinchAt;
    double m_swipe = 0;                // the pages follow the finger
    QTimer m_edge;                     // the pointer waits at the page's end while it marks: the next page comes
};

} // namespace qb
