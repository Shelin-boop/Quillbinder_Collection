#include "ui/QuickSearchKeys.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QCompleter>
#include <QEvent>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QToolButton>

namespace qb {
namespace quicksearch {

int nextChoice(const QAbstractItemModel *model, int from, int step)
{
    if (!model || (step != 1 && step != -1))
        return -1;
    const int rows = model->rowCount();
    for (int r = from + step; r >= 0 && r < rows; r += step)
        if (model->index(r, 0).flags() & Qt::ItemIsSelectable)
            return r;
    return -1;
}

namespace {

// (on the completer's list: installed after the completer's own filter, so it sees Down and Up first)
class HeadingSkipper : public QObject
{
public:
    explicit HeadingSkipper(QCompleter *c) : QObject(c), m_completer(c) {}

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress || !m_completer)
            return false;
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() != Qt::Key_Down && k->key() != Qt::Key_Up)
            return false;
        if ((k->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
            return false;
        QAbstractItemView *view = m_completer->popup();
        if (o != view || !view->isVisible() || !view->model())
            return false;
        const QModelIndex now = view->currentIndex();
        const int from = now.isValid() && (now.flags() & Qt::ItemIsSelectable) ? now.row() : -1;
        const int step = k->key() == Qt::Key_Down ? 1 : -1;
        const int next = from < 0 && step < 0 ? -1 : nextChoice(view->model(), from, step);
        if (next >= 0) {
            view->setCurrentIndex(view->model()->index(next, 0)); // (selects it; the field keeps what was typed: keepTextCompleter)
        } else if (step < 0 && from >= 0) {
            // Up from the first hit: no row is chosen, the field shows what was typed (as Qt's completer does it)
            if (view->selectionModel())
                view->selectionModel()->clear();
        }
        return true; // (a heading never becomes the current row)
    }

private:
    QPointer<QCompleter> m_completer;
};

// (on the field: the press is passed on, so the field takes the focus and places its cursor as always; the list drops down after
// it. A press on the field's clear button goes to the button, not to the field.)
class ClickDropper : public QObject
{
public:
    ClickDropper(QLineEdit *field, std::function<void()> refill) : QObject(field), m_field(field), m_refill(std::move(refill)) {}

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o != m_field || e->type() != QEvent::MouseButtonPress || !m_refill)
            return false;
        if (static_cast<QMouseEvent *>(e)->button() != Qt::LeftButton || m_field->text().trimmed().size() < 2)
            return false;
        QCompleter *c = m_field->completer();
        if (c && c->popup() && c->popup()->isVisible())
            return false;
        QTimer::singleShot(0, this, [this] {
            if (m_field && m_field->text().trimmed().size() >= 2)
                m_refill();
        });
        return false;
    }

private:
    QPointer<QLineEdit> m_field;
    std::function<void()> m_refill;
};

// (0.109.2) the text a row puts into the field: the field's own text, so it stays as it is
class KeepTextCompleter : public QCompleter
{
public:
    using QCompleter::QCompleter;
    QString pathFromIndex(const QModelIndex &) const override
    {
        auto *field = qobject_cast<QLineEdit *>(widget());
        return field ? field->text() : completionPrefix();
    }
};

} // namespace

QCompleter *keepTextCompleter(QAbstractItemModel *model, QObject *parent)
{
    return new KeepTextCompleter(model, parent);
}

void addTrailingAction(QLineEdit *field, QAction *action)
{
    if (!field || !action)
        return;
    field->addAction(action, QLineEdit::TrailingPosition);
    for (QToolButton *b : field->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
        if (b->defaultAction() == action)
            b->setVisible(action->isVisible());
}

void skipHeadings(QCompleter *completer)
{
    if (!completer || !completer->popup())
        return;
    completer->popup()->installEventFilter(new HeadingSkipper(completer));
}

void dropDownOnClick(QLineEdit *field, std::function<void()> refill)
{
    if (field)
        field->installEventFilter(new ClickDropper(field, std::move(refill)));
}

} // namespace quicksearch
} // namespace qb
