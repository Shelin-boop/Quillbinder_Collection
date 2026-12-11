#include "ui/BatteryWarning.h"

#include "core/ModelMemory.h"
#include "core/Power.h"
#include "ui/MainWindow.h"

#include <QAbstractButton>
#include <QMessageBox>
#include <QPushButton>

namespace qb {

BatteryWarning::BatteryWarning(QWidget *window) : QObject(window), m_window(window)
{
    power::Monitor &pm = power::Monitor::instance();
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    connect(&mm, &modelmem::ModelMemory::modelsChanged, this, [this] { consider(false); });
    connect(&mm, &modelmem::ModelMemory::used, this, [this] { consider(false); });
    connect(&pm, &power::Monitor::sourceChanged, this, [this](power::Source now, power::Source) {
        if (now == power::Source::Battery)
            consider(true);
        else if (m_box)
            m_box->close();   // plugged in again before an answer: the question is gone
    });
    connect(&pm, &power::Monitor::savingChanged, this, [this](bool on) {
        auto *w = qobject_cast<MainWindow *>(m_window);
        if (!w)
            return;
        if (on)
            w->showStatusNote(tr("Energy-saving mode: the AI functions use the smallest models and no graphics card until the computer is "
                                 "plugged in again."), 10000);
        else if (power::Monitor::instance().source() == power::Source::Mains)
            w->showStatusNote(tr("The computer is plugged in again: the energy-saving mode ended."), 8000);
    });
}

void BatteryWarning::consider(bool unplugged)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(unplugged);
    return;   // (Android: no warning; the mode is on by itself on battery)
#else
    power::Monitor &pm = power::Monitor::instance();
    if (!pm.onBattery() || pm.warnedThisTime() || pm.saving() || m_box)
        return;
    if (modelmem::ModelMemory::instance().models().isEmpty() && !modelmem::ModelMemory::instance().changeActive())
        return;   // no AI function works now
    show(unplugged);
#endif
}

void BatteryWarning::show(bool unplugged)
{
    power::Monitor::instance().setWarned();
    auto *box = new QMessageBox(m_window);
    box->setObjectName(QStringLiteral("batteryWarning"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setIcon(QMessageBox::Warning);
    box->setWindowTitle(tr("On Battery"));
    box->setText(unplugged ? tr("The computer was unplugged while an AI function is in use.")
                           : tr("An AI function started while the computer runs on battery."));
    box->setInformativeText(tr("The AI functions (Read Aloud, Speech Transcription, Translation Helper, Handwriting) use a lot of power, "
                               "and the battery may run down quickly. The energy-saving mode uses the smallest models and no graphics "
                               "card until the computer is plugged in again; what runs now goes on as it is."));
    QPushButton *saving = box->addButton(tr("Energy-Saving Mode"), QMessageBox::AcceptRole);
    saving->setObjectName(QStringLiteral("batterySaving"));
    QPushButton *cont = box->addButton(tr("Continue"), QMessageBox::RejectRole);
    cont->setObjectName(QStringLiteral("batteryContinue"));
    box->setDefaultButton(cont);
    connect(box, &QMessageBox::buttonClicked, this, [saving](QAbstractButton *b) {
        if (b == saving)
            power::Monitor::instance().setSaving(true);
    });
    m_box = box;
    box->show();
}

} // namespace qb
