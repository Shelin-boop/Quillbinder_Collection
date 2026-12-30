#include "ui/AccessAsk.h"

#include "ui/HintLabel.h"
#include "ui/RecoverySheet.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace qb {
namespace accessui {

using collab::KeyAccess;
using Right = crypto::projectkeys::Right;

namespace {
QLabel *line(QWidget *parent, const QString &name, bool hint = false)
{
    auto *l = new QLabel(parent);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText); // (names come from other devices)
    l->setWordWrap(true);
    if (hint)
        hintlabel::style(l);
    return l;
}
QPushButton *button(QWidget *parent, const QString &text, const QString &name)
{
    auto *b = new QPushButton(text, parent);
    b->setObjectName(name);
    b->setAutoDefault(false); // (a key pressed by chance lets nobody in)
    return b;
}
void windowOf(QDialog *d)
{
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setModal(false);
    d->setMinimumWidth(460);
}
} // namespace

// ================================================================== whose device it is

WhoseBox::WhoseBox(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    m_own = new QRadioButton(tr("It is one of my own devices"), this);
    m_own->setObjectName(QStringLiteral("whoseOwn"));
    m_own->setToolTip(tr("It may let in other devices and take their access away, as this one."));
    m_other = new QRadioButton(tr("It is somebody else's device"), this);
    m_other->setObjectName(QStringLiteral("whoseOther"));
    m_letsIn = new QCheckBox(tr("It may let in others"), this);
    m_letsIn->setObjectName(QStringLiteral("whoseLetsIn"));
    auto *group = new QButtonGroup(this);
    group->addButton(m_own);
    group->addButton(m_other);
    v->addWidget(m_own);
    v->addWidget(m_other);
    auto *in = new QHBoxLayout;
    in->addSpacing(style()->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth) + style()->pixelMetric(QStyle::PM_RadioButtonLabelSpacing));
    in->addWidget(m_letsIn);
    in->addStretch(1);
    v->addLayout(in);
    m_letsIn->setEnabled(false);
    for (QAbstractButton *b : {static_cast<QAbstractButton *>(m_own), static_cast<QAbstractButton *>(m_other), static_cast<QAbstractButton *>(m_letsIn)})
        connect(b, &QAbstractButton::toggled, this, [this] {
            m_letsIn->setEnabled(m_other->isChecked() && !m_other->isHidden());
            if (!m_other->isChecked())
                m_letsIn->setChecked(false);
            emit changed();
        });
}

void WhoseBox::set(Right mostly, bool mine)
{
    const bool owner = mostly == Right::Own;
    m_own->setVisible(owner);
    m_letsIn->setVisible(owner);
    if (!owner) // (somebody else's device gives no more than it has: reading and writing)
        m_other->setChecked(true);
    else if (mine)
        m_own->setChecked(true);
}

Right WhoseBox::right() const
{
    return m_own->isChecked() ? Right::Own : !m_other->isChecked() ? Right::None : m_letsIn->isChecked() ? Right::LetsIn : Right::Reader;
}

// ================================================================== the six digits

DigitsBox::DigitsBox(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    m_text = line(this, QStringLiteral("digitsText"));
    v->addWidget(m_text);
    m_code = new QLabel(this);
    m_code->setObjectName(QStringLiteral("digitsCode"));
    m_code->setTextFormat(Qt::PlainText);
    m_code->setAlignment(Qt::AlignCenter);
    m_code->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont f = m_code->font();
    f.setPointSizeF(f.pointSizeF() * 2.6);
    f.setBold(true);
    m_code->setFont(f);
    v->addWidget(m_code);
    auto *row = new QHBoxLayout;
    m_same = button(this, tr("Codes Match"), QStringLiteral("digitsSame"));
    m_differ = button(this, tr("They Differ"), QStringLiteral("digitsDiffer"));
    row->addStretch(1);
    row->addWidget(m_same);
    row->addWidget(m_differ);
    row->addStretch(1);
    v->addLayout(row);
    connect(m_same, &QPushButton::clicked, this, [this] {
        m_same->setEnabled(false);
        m_text->setText(tr("Now press Codes Match on the other device, too."));
        emit answered(true);
    });
    connect(m_differ, &QPushButton::clicked, this, [this] { emit answered(false); });
    hide();
}

void DigitsBox::show(const QString &other, const QString &code)
{
    m_text->setText(tr("This device and \"%1\" do not know each other yet. Compare these digits once with those that \"%1\" shows now, and press Codes Match on both only if they are the same.").arg(other));
    m_code->setText(code);
    m_code->setAccessibleName(tr("Six digits: %1").arg(code));
    m_same->setEnabled(true);
    setVisible(true);
}

// ================================================================== a device wants to open the project

AskDialog::AskDialog(KeyAccess *keys, const QString &uuid, const QString &device, QWidget *parent) : QDialog(parent), m_keys(keys), m_uuid(uuid), m_device(device)
{
    setObjectName(QStringLiteral("keyAsk"));
    setWindowTitle(tr("Open an Encrypted Project"));
    windowOf(this);
    auto *v = new QVBoxLayout(this);
    m_text = line(this, QStringLiteral("keyAskText"));
    v->addWidget(m_text);
    m_hint = line(this, QStringLiteral("keyAskHint"), true);
    v->addWidget(m_hint);
    m_whose = new WhoseBox(this);
    v->addWidget(m_whose);
    m_digits = new DigitsBox(this);
    v->addWidget(m_digits);
    m_note = line(this, QStringLiteral("keyAskNote"));
    m_note->hide();
    v->addWidget(m_note);
    v->addStretch(1);
    auto *row = new QHBoxLayout;
    m_allow = button(this, tr("Allow"), QStringLiteral("keyAskAllow"));
    m_refuse = button(this, tr("Refuse"), QStringLiteral("keyAskRefuse"));
    m_later = button(this, tr("Later"), QStringLiteral("keyAskLater"));
    m_later->setToolTip(tr("The device goes on waiting. The question is in the menu of the Live Sync button: Access to Projects..."));
    row->addWidget(m_allow);
    row->addWidget(m_refuse);
    row->addStretch(1);
    row->addWidget(m_later);
    v->addLayout(row);

    if (const KeyAccess::Ask *a = find())
        m_ask = *a;
    m_text->setText(tr("\"%1\" wants to open the encrypted project \"%2\". Allow it?").arg(m_ask.name, m_ask.title));
    QStringList hints;
    if (m_ask.removed)
        hints << tr("The access of this device was taken away before.");
    hints << tr("It gets the key of this project alone, by itself. No other project opens with it.");
    m_hint->setText(hints.join(QLatin1Char(' ')));
    m_whose->set(keys->rightHere(uuid), m_ask.mine);
    connect(m_whose, &WhoseBox::changed, this, [this] { refresh(); });
    connect(m_allow, &QPushButton::clicked, this, [this] { allow(); });
    connect(m_refuse, &QPushButton::clicked, this, [this] {
        if (m_keys)
            m_keys->refuse(m_uuid, m_device);
        QDialog::done(Rejected);
    });
    connect(m_later, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_digits, &DigitsBox::answered, this, [this](bool same) {
        if (m_keys)
            m_keys->answerCode(m_uuid, m_device, same);
    });
    connect(keys, &KeyAccess::asksChanged, this, [this] {
        if (!find() && m_step == Step::Question) // answered on another device, or the device does not wait any more
            QDialog::done(Rejected);
        else
            refresh();
    });
    connect(keys, &KeyAccess::codeReady, this, [this](const QString &u, const QString &d) {
        if (u != m_uuid || d != m_device || !m_keys)
            return;
        for (const KeyAccess::Code &c : m_keys->codes())
            if (c.uuid == u && c.device == d) {
                m_step = Step::Digits;
                m_note->hide();
                m_digits->show(m_ask.name, c.code);
                refresh();
            }
    });
    connect(keys, &KeyAccess::codeEnded, this, [this](const QString &u, const QString &d, bool same, const QString &reason) {
        if (u != m_uuid || d != m_device)
            return;
        m_digits->hide();
        if (same) {
            m_step = Step::Giving;
            refresh();
        } else {
            fail(codeText(reason));
        }
    });
    connect(keys, &KeyAccess::decided, this, [this](const QString &u, const QString &d, bool ok, const QString &why) {
        if (u != m_uuid || d != m_device)
            return;
        if (ok)
            QDialog::done(Accepted);
        else
            fail(why);
    });
    connect(keys, &QObject::destroyed, this, [this] { QDialog::done(Rejected); });
    refresh();
}

const KeyAccess::Ask *AskDialog::find()
{
    if (!m_keys)
        return nullptr;
    const QList<KeyAccess::Ask> all = m_keys->asks();
    for (const KeyAccess::Ask &a : all)
        if (a.uuid == m_uuid && a.device == m_device) {
            m_ask = a;
            return &m_ask;
        }
    return nullptr;
}

void AskDialog::refresh()
{
    const bool question = m_step == Step::Question;
    m_whose->setEnabled(question);
    m_whose->setVisible(m_step != Step::Digits);
    m_hint->setVisible(question);
    m_allow->setVisible(question);
    m_refuse->setVisible(question);
    m_allow->setEnabled(m_whose->right() != Right::None);
    m_allow->setToolTip(m_allow->isEnabled() ? QString() : tr("Say whose device it is first."));
    m_later->setText(question ? tr("Later") : tr("Close"));
    if (m_step == Step::Giving) {
        m_note->setText(tr("Letting \"%1\" in...").arg(m_ask.name));
        m_note->show();
    }
    adjustSize();
}

void AskDialog::allow()
{
    if (!m_keys)
        return;
    m_step = Step::Giving;
    refresh();
    QString why;
    if (!m_keys->letIn(m_uuid, m_device, m_whose->right(), &why))
        fail(why);
}

void AskDialog::fail(const QString &why)
{
    m_step = Step::Question;
    refresh();
    m_note->setText(why.isEmpty() ? tr("This did not work. Try it again.") : why);
    m_note->show();
    m_allow->setVisible(find() != nullptr);
    m_refuse->setVisible(find() != nullptr);
    adjustSize();
}

void AskDialog::done(int r)
{
    if (m_step == Step::Digits && m_keys) // (closed while the digits are there: nobody has compared them)
        m_keys->answerCode(m_uuid, m_device, false);
    QDialog::done(r);
}

QString codeText(const QString &reason)
{
    if (reason == QLatin1String("MISMATCH") || reason == QLatin1String("COMMITMENT"))
        return DigitsBox::tr("The digits were not the same on both devices, or one of them was closed. Nobody was let in. If they really differed, somebody may be in between: "
                             "pair the two devices with each other in your own network instead.");
    if (reason == QLatin1String("LINK") || reason == QLatin1String("PAIRING_CLOSED"))
        return DigitsBox::tr("The connection ended before the digits were confirmed on both devices. Nobody was let in. Try it again when both are at hand.");
    return DigitsBox::tr("The two devices could not compare digits (%1). Try it again.").arg(reason);
}

// ================================================================== this device waits

WaitDialog::WaitDialog(KeyAccess *keys, const QString &uuid, QWidget *parent) : QDialog(parent), m_keys(keys), m_uuid(uuid)
{
    setObjectName(QStringLiteral("keyWait"));
    setWindowTitle(tr("Open an Encrypted Project"));
    windowOf(this);
    auto *v = new QVBoxLayout(this);
    m_text = line(this, QStringLiteral("keyWaitText"));
    v->addWidget(m_text);
    m_note = line(this, QStringLiteral("keyWaitNote"), true);
    v->addWidget(m_note);
    m_digits = new DigitsBox(this);
    v->addWidget(m_digits);
    v->addStretch(1);
    auto *row = new QHBoxLayout;
    m_words = button(this, tr("Type the Six Words..."), QStringLiteral("keyWaitWords"));
    m_words->setToolTip(tr("The words of the project's recovery sheet open it without another device."));
    m_again = button(this, tr("Ask Again"), QStringLiteral("keyWaitAgain"));
    m_open = button(this, tr("Open the Project"), QStringLiteral("keyWaitOpen"));
    m_close = button(this, tr("Close"), QStringLiteral("keyWaitClose"));
    row->addWidget(m_words);
    row->addWidget(m_again);
    row->addStretch(1);
    row->addWidget(m_open);
    row->addWidget(m_close);
    v->addLayout(row);
    connect(m_words, &QPushButton::clicked, this, [this] { typeWords(); });
    connect(m_again, &QPushButton::clicked, this, [this] {
        if (m_keys)
            m_keys->askAgain(m_uuid);
    });
    connect(m_open, &QPushButton::clicked, this, [this] {
        emit openProject(m_folder);
        QDialog::done(Accepted);
    });
    connect(m_close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_digits, &DigitsBox::answered, this, [this](bool same) {
        if (m_keys)
            m_keys->answerCode(m_uuid, m_with, same);
    });
    connect(keys, &KeyAccess::waitChanged, this, [this](const QString &u) {
        if (u == m_uuid)
            refresh();
    });
    connect(keys, &KeyAccess::codeReady, this, [this](const QString &u, const QString &) {
        if (u == m_uuid)
            refresh();
    });
    connect(keys, &KeyAccess::codeEnded, this, [this](const QString &u, const QString &, bool same, const QString &reason) {
        if (u != m_uuid)
            return;
        refresh();
        if (!same)
            m_note->setText(codeText(reason));
    });
    connect(keys, &QObject::destroyed, this, [this] { QDialog::done(Rejected); });
    refresh();
}

void WaitDialog::refresh()
{
    if (!m_keys)
        return;
    using Wait = KeyAccess::Wait;
    Wait w;
    bool waits = false;
    for (const Wait &x : m_keys->waits())
        if (x.uuid == m_uuid) {
            w = x;
            waits = true;
            m_title = x.title;
            m_sheet = x.sheet;
        }
    m_with.clear();
    for (const KeyAccess::Code &c : m_keys->codes())
        if (c.uuid == m_uuid && !c.asked) {
            if (m_with != c.device)
                m_digits->show(c.name, c.code);
            m_with = c.device;
        }
    if (m_with.isEmpty())
        m_digits->hide();
    if (!waits) {
        m_text->setText(m_folder.isEmpty() ? tr("This device has access to \"%1\" now. The project is being copied...").arg(m_title)
                                           : tr("\"%1\" is on this device now.").arg(m_title));
        m_note->clear();
    } else {
        const QString words = m_sheet.isEmpty() ? QString() : tr("If none of them is at hand: the six words of recovery sheet %1 open it, too.").arg(m_sheet);
        switch (w.state) {
        case Wait::Asking:
            m_text->setText(tr("\"%1\" is encrypted with a key of its own. One of the devices that open it has to let this one in: the question is shown there.").arg(m_title));
            m_note->setText(words);
            break;
        case Wait::Refused:
            m_text->setText(tr("The question whether this device may open \"%1\" was answered with no.").arg(m_title));
            m_note->setText(tr("You can ask again after a moment."));
            break;
        case Wait::Stranger:
            m_text->setText(tr("\"%1\" let this device into \"%2\", but the two devices do not know each other. Ask again: then both show six digits to compare.").arg(w.text, m_title));
            m_note->setText(words);
            break;
        case Wait::Problem:
            m_text->setText(tr("This device cannot open \"%1\" yet. %2").arg(m_title, w.text));
            m_note->setText(words);
            break;
        }
    }
    m_note->setVisible(!m_note->text().isEmpty() && m_with.isEmpty());
    m_words->setVisible(waits && m_with.isEmpty());
    m_words->setEnabled(!m_sheet.isEmpty());
    m_again->setVisible(waits && w.state != Wait::Asking && m_with.isEmpty());
    m_open->setVisible(!waits && !m_folder.isEmpty());
    adjustSize();
}

void WaitDialog::arrived(const QString &folder)
{
    m_folder = folder;
    refresh();
}

void WaitDialog::typeWords()
{
    QPointer<WaitDialog> self = this;
    sheetui::askWords(this, tr("Open an Encrypted Project"), tr("Type the six words of the recovery sheet of \"%1\". This device is then one of your own for this project.").arg(m_title), m_sheet,
                      tr("Open the Project"), [self](const QString &words) -> QString {
                          QString why;
                          if (!self || !self->m_keys || self->m_keys->typeWords(self->m_uuid, words, &why))
                              return QString();
                          return why.isEmpty() ? tr("These are not the words of sheet %1. Compare the number on your sheet, and each word.").arg(self->m_sheet) : why;
                      });
}

void WaitDialog::done(int r)
{
    if (!m_with.isEmpty() && m_keys)
        m_keys->answerCode(m_uuid, std::exchange(m_with, QString()), false);
    QDialog::done(r);
}

} // namespace accessui
} // namespace qb
