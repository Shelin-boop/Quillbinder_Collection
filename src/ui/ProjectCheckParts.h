#pragma once
// What the pages of Project > Check and Clean Up... have in common (ProjectCheckDialog.cpp: the look and what it found; ProjectCheckDialogClean.cpp: the cleanup)
#include "core/ProjectCheck.h"

#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>

namespace qb {
namespace checkparts {

inline constexpr int kRow = Qt::UserRole + 1; // the row's place in the result

inline QLabel *text(const QString &t, QWidget *parent, const char *name)
{
    auto *l = new QLabel(t, parent);
    l->setObjectName(QLatin1String(name));
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return l;
}

inline QPushButton *button(const QString &t, QWidget *parent, const char *name)
{
    auto *b = new QPushButton(t, parent);
    b->setObjectName(QLatin1String(name));
    b->setAutoDefault(false);
    return b;
}

// (what is smaller than 1 kB counts as 1 kB: "bytes" has no German word in Qt)
inline QString amount(qint64 b)
{
    const qint64 bytes = b > 0 ? qMax<qint64>(b, 1000) : 0;
    return bytes == 0 ? QStringLiteral("0 kB") : QLocale().formattedDataSize(bytes, bytes < 1000 * 1000 ? 0 : 1, QLocale::DataSizeSIFormat);
}

inline QString day(const QDateTime &t) { return t.toString(QStringLiteral("yyyy-MM-dd HH:mm")); }

inline QTreeWidget *table(QWidget *parent, const char *name, const QStringList &columns)
{
    auto *t = new QTreeWidget(parent);
    t->setObjectName(QLatin1String(name));
    t->setRootIsDecorated(false);
    t->setUniformRowHeights(true);
    t->setAlternatingRowColors(true);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setHeaderLabels(columns);
    t->header()->setStretchLastSection(true);
    return t;
}

inline void fit(QTreeWidget *t, int most)
{
    for (int i = 0; i + 1 < t->columnCount(); ++i) {
        t->resizeColumnToContents(i);
        t->setColumnWidth(i, qMin(t->columnWidth(i) + 8, most));
    }
}

struct AreaText {
    QString name, suggestion, what;
};
AreaText textOf(const projectcheck::AreaSum &s, const projectcheck::Result &r);
QString stateOf(const projectcheck::Copy &c); // of a backup or a copy: whether it stays, and why it was not opened

} // namespace checkparts
} // namespace qb
