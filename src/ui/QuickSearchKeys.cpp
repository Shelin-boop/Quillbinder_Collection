#include "ui/QuickSearchKeys.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QCompleter>
#include <QEvent>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPointer>
#include <QSignalBlocker>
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
        if ((k->modifiers() & ~Qt::KeypadModifier) != Qt::NoModifier)
            return false;
        QAbstractItemView *view = m_completer->popup();
        if (o != view || !view->isVisible() || !view->model())
            return false;
        const QModelIndex now = view->currentIndex();
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            if (!now.isValid() || !(now.flags() & Qt::ItemIsSelectable))
                return false;
            // Navigate by the selected index. A result title is not a completion of the query.
            Q_EMIT m_completer->activated(now);
            return true;
        }
        if (k->key() != Qt::Key_Down && k->key() != Qt::Key_Up)
            return false;
        const int from = now.isValid() && (now.flags() & Qt::ItemIsSelectable) ? now.row() : -1;
        const int step = k->key() == Qt::Key_Down ? 1 : -1;
        const int next = from < 0 && step < 0 ? -1 : nextChoice(view->model(), from, step);
        if (next >= 0) {
            view->setCurrentIndex(view->model()->index(next, 0));
        } else if (step < 0 && from >= 0) {
            // Up from the first hit: no row is chosen, the field shows what was typed (as Qt's completer does it)
            // Qt emits an empty completion when the current index becomes invalid.
            // That must not clear the query and destroy the list being navigated.
            const QSignalBlocker keepQuery(m_completer.data());
            if (view->selectionModel())
                view->selectionModel()->clear();
        }
        return true; // (a heading never becomes the current row)
    }

private:
    QPointer<QCompleter> m_completer;
};

} // namespace

void skipHeadings(QCompleter *completer)
{
    if (!completer || !completer->popup())
        return;
    completer->popup()->installEventFilter(new HeadingSkipper(completer));
}

void addTrailingAction(QLineEdit *field, QAction *action)
{
    if (!field || !action)
        return;
    const bool shown = action->isVisible();
    field->addAction(action, QLineEdit::TrailingPosition);
    action->setVisible(shown);
    for (QToolButton *b : field->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
        if (b->defaultAction() == action)
            b->setVisible(shown);
}

} // namespace quicksearch
} // namespace qb
