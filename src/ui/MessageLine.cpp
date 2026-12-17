#include "MessageLine.h"

#include "FullMessageDialog.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>

namespace qb {

MessageLine::MessageLine(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("messageLine"));
    setAutoFillBackground(false);
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(6, 2, 6, 2);
    l->setSpacing(6);
    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("messageLineText"));
    m_label->setTextFormat(Qt::PlainText);
    m_label->setWordWrap(true);
    m_label->setMinimumWidth(1);
    m_label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    l->addWidget(m_label, 1);
    m_link = new QLabel(this);
    m_link->setObjectName(QStringLiteral("messageLineLink"));
    m_link->setTextFormat(Qt::RichText);
    m_link->hide();
    l->addWidget(m_link);
    connect(m_link, &QLabel::linkActivated, this, [this] {
        const auto fn = m_action;
        dismiss();
        if (fn)
            fn();
    });
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &MessageLine::dismiss);
    hide();
}

void MessageLine::post(const QString &text, int ms, const QString &linkText, std::function<void()> linkAction, const QString &tip)
{
    if (text.isEmpty())
        return;
    Msg m;
    m.text = text;
    m.linkText = linkText;
    m.action = std::move(linkAction);
    m.tip = tip;
    m.ms = ms > 0 ? ms : (linkText.isEmpty() ? 5000 : 10000);
    m_queue.enqueue(m);
    if (m_text.isEmpty())
        showNext();
}

void MessageLine::showNext()
{
    if (m_queue.isEmpty()) {
        m_text.clear();
        m_action = nullptr;
        m_shownMs = 0;
        m_timer->stop();
        m_link->hide();
        if (!shownStanding().isEmpty()) {   // 0.99.0: the standing text (0.103.1: the one set last)
            setShown(shownStanding());
            m_label->setToolTip(m_inline && isCutOff() ? m_full : QString());
            setToolTip(m_label->toolTip());
            show();
            return;
        }
        setShown(QString());
        m_label->setToolTip(QString());
        setToolTip(QString());
        if (!m_inline)
            hide();
        return;
    }
    const Msg m = m_queue.dequeue();
    m_current = m;
    m_text = m.text;
    m_action = m.action;
    m_shownMs = m.ms;
    setShown(m.text);
    if (!m_inline)
        m_label->setMaximumHeight(kMaxLines * m_label->fontMetrics().lineSpacing() + 2);
    const QString tip = m_inline && isCutOff() ? (m.tip.isEmpty() ? m.text : m.text + QStringLiteral("\n") + m.tip) : m.tip;
    m_label->setToolTip(tip);
    setToolTip(tip);
    if (!m.linkText.isEmpty()) {
        m_link->setText(QStringLiteral("<a href=\"#\">%1</a>").arg(m.linkText.toHtmlEscaped()));
        m_link->setToolTip(m.tip);
        m_link->show();
    } else {
        m_link->hide();
    }
    show();
    m_timer->start(m.ms);
}

void MessageLine::setStatus(const QString &text) { setStanding(QStringLiteral("status"), text); }

void MessageLine::setStanding(const QString &key, const QString &text)
{
    if (standing(key) == text && (text.isEmpty() || shownStanding() == text))
        return;
    for (int i = int(m_standing.size()) - 1; i >= 0; --i)
        if (m_standing.at(i).first == key)
            m_standing.removeAt(i);
    if (!text.isEmpty())
        m_standing.append({key, text});
    if (m_text.isEmpty())   // no timed message is shown: show or hide the standing text now
        showNext();
}

QString MessageLine::standing(const QString &key) const
{
    for (const auto &s : m_standing)
        if (s.first == key)
            return s.second;
    return QString();
}

void MessageLine::setInline(bool on)
{
    m_inline = on;
    m_label->setWordWrap(!on);
    // inline: the label takes the width the line gets and never asks for more (a long text must not keep the inspector wide)
    m_label->setSizePolicy(on ? QSizePolicy::Ignored : QSizePolicy::Preferred, m_label->sizePolicy().verticalPolicy());
    if (on) {
        m_label->setMaximumHeight(QWIDGETSIZE_MAX);
        show();
    } else if (m_text.isEmpty() && shownStanding().isEmpty()) {
        hide();
    }
    setShown(m_full);
}

// the label's text: inline, cut off with "..." to the width it has
void MessageLine::setShown(const QString &text)
{
    m_full = text;
    if (!m_inline) {
        m_label->setText(text);
        return;
    }
    const int w = qMax(1, m_label->width());
    const QFontMetrics fm = m_label->fontMetrics();
    m_label->setText(fm.horizontalAdvance(text) <= w ? text : fm.elidedText(text, Qt::ElideRight, w).replace(QChar(0x2026), QStringLiteral("...")));
}

void MessageLine::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (m_inline)
        setShown(m_full);
}

void MessageLine::dismiss()
{
    m_timer->stop();
    m_text.clear();
    showNext();
}

void MessageLine::postNow(const QString &text, int ms, const QString &linkText, std::function<void()> linkAction)
{
    if (text.isEmpty())
        return;
    if (!m_text.isEmpty())
        m_queue.prepend(m_current);
    Msg m;
    m.text = text;
    m.linkText = linkText;
    m.action = std::move(linkAction);
    m.ms = ms > 0 ? ms : (linkText.isEmpty() ? 5000 : 10000);
    m_queue.prepend(m);
    m_timer->stop();
    m_text.clear();
    showNext();
}

void MessageLine::withdraw(const QString &text)
{
    for (int i = int(m_queue.size()) - 1; i >= 0; --i)
        if (m_queue.at(i).text == text)
            m_queue.removeAt(i);
    if (!text.isEmpty() && m_text == text)
        dismiss();
}

void MessageLine::clearAll()
{
    m_queue.clear();
    dismiss();
}

void MessageLine::paintEvent(QPaintEvent *)
{
    if (m_inline)
        return; // (inline: the bottom line's own color)
    QPainter p(this);
    QColor c = palette().color(QPalette::Highlight);
    c.setAlpha(40);
    p.fillRect(rect(), c);
    p.setPen(palette().color(QPalette::Mid));
    p.drawLine(0, 0, width(), 0);
}

// The label shows at most kMaxLines lines; a longer message is cut off (0.100.0, item 134).
bool MessageLine::isCutOff() const
{
    if (m_text.isEmpty() && shownStanding().isEmpty())
        return false;
    const int w = qMax(1, m_label->width());
    if (m_inline)
        return m_label->fontMetrics().horizontalAdvance(m_full) > w;
    const int lines = m_label->fontMetrics().boundingRect(QRect(0, 0, w, 100000), Qt::TextWordWrap, m_label->text()).height()
                      / qMax(1, m_label->fontMetrics().lineSpacing());
    return lines > kMaxLines;
}

void MessageLine::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && !m_text.isEmpty() && isCutOff()) {
        FullMessageDialog::showFull(this, m_text);
        dismiss();
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && m_text.isEmpty() && m_inline && isCutOff()) { // (0.103.1: a standing text cut off)
        FullMessageDialog::showFull(this, m_full);
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && !m_text.isEmpty()) {
        dismiss();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

} // namespace qb
