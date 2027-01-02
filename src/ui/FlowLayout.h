#pragma once
// A layout that puts its widgets side by side and goes on in the next line when a line is full (chips, a bar of buttons in a narrow window).
// 0.116.0: out of ObjectsUi.cpp, for the story window as well.
#include <QLayout>
#include <QList>
#include <QWidget>

namespace qb {

class FlowLayout : public QLayout
{
public:
    FlowLayout(QWidget *parent, int hSpacing = 4, int vSpacing = 4) : QLayout(parent), m_h(hSpacing), m_v(vSpacing)
    {
        setContentsMargins(0, 0, 0, 0);
    }
    ~FlowLayout() override
    {
        while (QLayoutItem *it = takeAt(0))
            delete it;
    }
    void addItem(QLayoutItem *item) override { m_items << item; }
    int count() const override { return int(m_items.size()); }
    QLayoutItem *itemAt(int i) const override { return m_items.value(i); }
    QLayoutItem *takeAt(int i) override { return i >= 0 && i < m_items.size() ? m_items.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return doLayout(QRect(0, 0, w, 0), true); }
    void setGeometry(const QRect &r) override
    {
        QLayout::setGeometry(r);
        doLayout(r, false);
    }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override
    {
        QSize s;
        for (QLayoutItem *it : m_items)
            s = s.expandedTo(it->minimumSize());
        const QMargins m = contentsMargins();
        return s + QSize(m.left() + m.right(), m.top() + m.bottom());
    }

private:
    int doLayout(const QRect &rect, bool test) const
    {
        const QMargins m = contentsMargins();
        const QRect r = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
        int x = r.x(), y = r.y(), line = 0;
        for (QLayoutItem *it : m_items) {
            if (it->widget() && it->widget()->isHidden())
                continue;
            const QSize sz = it->sizeHint();
            int next = x + sz.width() + m_h;
            if (next - m_h > r.right() && line > 0) {
                x = r.x();
                y = y + line + m_v;
                next = x + sz.width() + m_h;
                line = 0;
            }
            if (!test)
                it->setGeometry(QRect(QPoint(x, y), sz));
            x = next;
            line = qMax(line, sz.height());
        }
        return y + line - rect.y() + m.bottom();
    }
    QList<QLayoutItem *> m_items;
    int m_h, m_v;
};

} // namespace qb
