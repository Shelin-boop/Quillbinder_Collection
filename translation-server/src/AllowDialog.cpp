#include "AllowDialog.h"

#include "ServerCore.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <utility>

namespace qbts {

AllowDialog::AllowDialog(ServerCore *core, QWidget *parent)
    : QDialog(parent)
    , m_core(core)
{
    setObjectName(QStringLiteral("allowDialog"));
    setWindowTitle(QStringLiteral("Quillbinder Translation Server"));
    setWindowFlag(Qt::WindowStaysOnTopHint);
    setMinimumWidth(440);
    auto *l = new QVBoxLayout(this);
    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("allowText"));
    m_text->setWordWrap(true);
    l->addWidget(m_text);
    auto *hint = new QLabel(tr("Allow only a device that you are connecting right now. It is let in by itself from then on, from other networks too (through a "
                               "VPN), until you remove it from the list."), this);
    hint->setWordWrap(true);
    l->addWidget(hint);
    l->addStretch(1);
    auto *row = new QHBoxLayout;
    m_allow = new QPushButton(tr("Allow"), this);
    m_allow->setObjectName(QStringLiteral("allowYes"));
    m_refuse = new QPushButton(tr("Don't Allow"), this);
    m_refuse->setObjectName(QStringLiteral("allowNo"));
    row->addStretch(1);
    row->addWidget(m_allow);
    row->addWidget(m_refuse);
    l->addLayout(row);
    for (QPushButton *b : {m_allow, m_refuse}) {
        b->setAutoDefault(false);   // (Enter, typed for another window, answers nothing)
        connect(b, &QPushButton::clicked, this, [this, b] { done(b == m_allow ? Accepted : Rejected); });
    }
    m_pause.setSingleShot(true);
    m_pause.setInterval(kPauseMs);
    connect(&m_pause, &QTimer::timeout, this, [this] {
        m_allow->setEnabled(true);
        m_refuse->setEnabled(true);
    });
    connect(m_core, &ServerCore::deviceAsks, this, &AllowDialog::ask);
    connect(m_core, &ServerCore::deviceAnswered, this, [this] {
        m_open = false;
        if (isVisible())
            QDialog::done(Rejected);
    });
}

void AllowDialog::ask(const QString &name, const QString &address)
{
    m_open = true;
    m_text->setText(tr("<b>%1</b> (%2) wants to translate with this computer. Allow this device?").arg(name.toHtmlEscaped(), address.toHtmlEscaped()));
    m_allow->setEnabled(false);
    m_refuse->setEnabled(false);
    setFocus();   // (on no button: the space bar answers nothing either)
    show();
    raise();
    activateWindow();
    m_pause.start();
}

// (closed in any other way than with "Allow": that is no yes)
void AllowDialog::done(int result)
{
    const bool open = std::exchange(m_open, false);
    QDialog::done(result);
    if (open)
        m_core->answerDevice(result == Accepted);
}

} // namespace qbts
