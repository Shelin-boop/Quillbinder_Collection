#include "FullMessageDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

namespace qb {

FullMessageDialog::FullMessageDialog(const QString &text, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("fullMessageDialog"));
    setWindowTitle(tr("Message"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *l = new QVBoxLayout(this);
    m_edit = new QPlainTextEdit(this);
    m_edit->setObjectName(QStringLiteral("fullMessageText"));
    m_edit->setReadOnly(true);
    m_edit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_edit->setPlainText(text);
    l->addWidget(m_edit, 1);
    auto *box = new QDialogButtonBox(this);
    QPushButton *copy = box->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    copy->setObjectName(QStringLiteral("fullMessageCopy"));
    copy->setAutoDefault(false);
    QPushButton *close = box->addButton(tr("Close"), QDialogButtonBox::RejectRole);
    close->setObjectName(QStringLiteral("fullMessageClose"));
    close->setDefault(true);
    connect(copy, &QPushButton::clicked, this, &FullMessageDialog::copyText);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    l->addWidget(box);
    // small: at most 480 x 320 and 90 % of the window it belongs to, but not smaller than 260 x 160 and never larger than the
    // screen (a tablet's small interface, Android)
    QSize size(480, 320);
    if (QWidget *top = parent ? parent->window() : nullptr)
        size = size.boundedTo(QSize(top->width() * 9 / 10, top->height() * 9 / 10));
    size = size.expandedTo(QSize(260, 160));
    if (QScreen *sc = QApplication::primaryScreen())
        size = size.boundedTo(QSize(sc->availableSize().width() * 9 / 10, sc->availableSize().height() * 9 / 10));
    QSize avail = size;
    resize(avail);
}

QString FullMessageDialog::text() const { return m_edit->toPlainText(); }

void FullMessageDialog::copyText()
{
    if (QClipboard *c = QApplication::clipboard())
        c->setText(m_edit->toPlainText());
}

FullMessageDialog *FullMessageDialog::showFull(QWidget *parent, const QString &text)
{
    if (parent) {
        const auto old = parent->window()->findChildren<FullMessageDialog *>(QStringLiteral("fullMessageDialog"), Qt::FindDirectChildrenOnly);
        for (FullMessageDialog *d : old)
            d->close();
    }
    auto *d = new FullMessageDialog(text, parent ? parent->window() : nullptr);
    d->setWindowModality(Qt::NonModal);
    d->show();
    return d;
}

} // namespace qb
