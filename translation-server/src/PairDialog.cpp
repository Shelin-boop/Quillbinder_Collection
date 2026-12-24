#include "PairDialog.h"

#include "ServerCore.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace qbts {

PairDialog::PairDialog(ServerCore *core, const QString &where, QWidget *parent)
    : QDialog(parent)
    , m_core(core)
    , m_where(where)
{
    setObjectName(QStringLiteral("pairDialog"));
    setWindowTitle(tr("Pair a Device"));
    setMinimumWidth(460);
    auto *l = new QVBoxLayout(this);
    m_text = new QLabel(this);
    m_text->setObjectName(QStringLiteral("pairText"));
    m_text->setWordWrap(true);
    l->addWidget(m_text);
    m_code = new QLabel(this);
    m_code->setObjectName(QStringLiteral("pairCode"));
    m_code->setAlignment(Qt::AlignCenter);
    QFont f = m_code->font();
    f.setPointSizeF(f.pointSizeF() * 3);
    f.setBold(true);
    m_code->setFont(f);
    m_code->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_code);
    m_hint = new QLabel(this);
    m_hint->setObjectName(QStringLiteral("pairHint"));
    m_hint->setWordWrap(true);
    m_hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_hint);
    l->addStretch(1);
    auto *row = new QHBoxLayout;
    m_match = new QPushButton(tr("Codes Match"), this);
    m_match->setObjectName(QStringLiteral("pairMatch"));
    m_differ = new QPushButton(tr("They Differ"), this);
    m_differ->setObjectName(QStringLiteral("pairDiffer"));
    m_again = new QPushButton(tr("Try Again"), this);
    m_again->setObjectName(QStringLiteral("pairAgain"));
    m_close = new QPushButton(tr("Close"), this);
    m_close->setObjectName(QStringLiteral("pairClose"));
    for (QPushButton *b : {m_match, m_differ, m_again, m_close})
        b->setAutoDefault(false);   // (Enter confirms no code by accident)
    row->addWidget(m_match);
    row->addWidget(m_differ);
    row->addStretch(1);
    row->addWidget(m_again);
    row->addWidget(m_close);
    l->addLayout(row);

    connect(m_match, &QPushButton::clicked, this, [this] {
        m_match->setEnabled(false);
        m_differ->setEnabled(false);
        m_hint->setText(tr("Now confirm the code on the other device too."));
        m_core->confirm(true);
    });
    connect(m_differ, &QPushButton::clicked, this, [this] { m_core->confirm(false); });
    connect(m_again, &QPushButton::clicked, this, &PairDialog::begin);
    connect(m_close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_core, &ServerCore::pairingCode, this, &PairDialog::showCode);
    connect(m_core, &ServerCore::pairingFinished, this, &PairDialog::ended);
    connect(m_core, &ServerCore::pairingWindowChanged, this, &PairDialog::tick);
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &PairDialog::tick);
    begin();
}

void PairDialog::begin()
{
    m_paired = false;
    m_code->clear();
    m_code->hide();
    m_match->hide();
    m_differ->hide();
    m_again->hide();
    m_close->setText(tr("Cancel"));
    QString why;
    if (!m_core->openPairing(&why)) {
        m_waiting = false;
        m_text->setText(why);
        m_hint->clear();
        m_again->show();
        return;
    }
    m_waiting = true;
    m_text->setText(tr("<b>Now on the other device, in Quillbinder:</b> open File &gt; Options &gt; Translation Helper and press "
                       "\"Set Up...\" under \"Translation server\". This server appears in the list there."));
    m_timer.start();
    tick();
}

void PairDialog::tick()
{
    if (!m_waiting)
        return;
    if (!m_core->isPairingOpen()) {
        m_waiting = false;
        m_timer.stop();
        m_text->setText(tr("No device has come. Is it in the same network, and is the firewall open (step 2)?"));
        m_hint->clear();
        m_again->show();
        m_close->setText(tr("Close"));
        return;
    }
    const int s = int(m_core->pairingRemainingMs() / 1000);
    m_hint->setText(tr("Waiting for a device: %1:%2 left. If the list there stays empty, type in this address: %3")
                        .arg(s / 60)
                        .arg(s % 60, 2, 10, QLatin1Char('0'))
                        .arg(m_where));
}

void PairDialog::showCode(const QString &code, const QString &device)
{
    m_waiting = false;
    m_timer.stop();
    m_device = device;
    m_text->setText(tr("<b>%1</b> wants to use this server. Does it show the same six digits?").arg(device.toHtmlEscaped()));
    m_code->setText(code);
    m_code->show();
    m_hint->setText(tr("Digits that differ mean that another device answered: press \"They Differ\"."));
    m_match->setEnabled(true);
    m_differ->setEnabled(true);
    m_match->show();
    m_differ->show();
    m_again->hide();
}

void PairDialog::ended(bool ok, const QString &reason)
{
    m_waiting = false;
    m_timer.stop();
    m_paired = ok;
    m_code->hide();
    m_match->hide();
    m_differ->hide();
    m_hint->clear();
    m_close->setText(tr("Close"));
    m_again->setVisible(!ok);
    if (ok)
        m_text->setText(tr("<b>%1</b> is paired and can translate with this server from now on.").arg(m_device.toHtmlEscaped()));
    else if (reason == QLatin1String("MISMATCH"))
        m_text->setText(tr("The devices are not paired: the codes were not confirmed on both sides."));
    else
        m_text->setText(tr("The devices are not paired: the connection ended too early."));
}

void PairDialog::done(int result)
{
    if (!m_paired && m_match->isVisible() && m_match->isEnabled())
        m_core->confirm(false);   // (closed over an open question: that is no yes)
    m_core->closePairing();
    QDialog::done(result);
}

} // namespace qbts
